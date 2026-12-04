"""Jetson simulator for testing the GUI admin mode without hardware.

Usage (GUI server must already be listening):
    py gui\\fake_jetson.py --host 127.0.0.1 --port 5000
In the GUI set "Jetson IP" to 127.0.0.1 before START SERVER.

It answers MANUAL_MODE / MANUAL_CMD / STOP / COMMAND and sends STATUS,
AXIS_STATUS and E84_STATUS periodically. Motions finish after ~1.5 s.
"""
import argparse
import socket
import struct
import threading
import time

import protocol as P

MOVE_SECONDS = 1.5


class FakeJetson:
    def __init__(self, sock):
        self.sock = sock
        self.lock = threading.Lock()
        self.state = 0          # INIT
        self.fault = 0
        self.armed = {P.AXIS_X: False, P.AXIS_Z: False}
        self.x_at_lp = False
        self.z_down = False
        self.gripped = False
        self.pending = None     # (action, finish_time)

    def send(self, frame):
        with self.lock:
            self.sock.sendall(frame)

    def result(self, result, action, device_error=0, reason=0):
        print(f"-> {P.RESULT_NAMES[result]} {P.action_label(action)} dev={device_error} reason={reason}")
        self.send(P.make_frame(P.MSG_MANUAL_RESULT, P.pack_manual_result(result, action, device_error, reason)))

    # ------------------------------------------------------------ periodic
    def axis_frames(self):
        now = time.monotonic()
        moving = self.pending is not None and now < self.pending[1]
        busy_axis = P.ACTION_INFO[self.pending[0]][1] if self.pending else None
        frames = []
        for axis in (P.AXIS_X, P.AXIS_Z):
            flags = P.AXIS_FLAG_LINK | P.AXIS_FLAG_HEARTBEAT | P.AXIS_FLAG_FRESH
            if self.armed[axis]:
                flags |= P.AXIS_FLAG_ARMED
            state = P.AXIS_STATE_MOVING if moving and busy_axis == axis else 1
            if axis == P.AXIS_X:
                sensors = 0x02 if self.x_at_lp else 0x01
                position = 4000 if self.x_at_lp else 0
                stage = (2 if self.pending[0] == P.Action.X_TO_LP else 1) if state == P.AXIS_STATE_MOVING else 0
            else:
                sensors = (0x02 if self.z_down else 0x01) | (0x04 if self.gripped else 0)
                position = 1000 if self.z_down else 0
                stage = 3 if state == P.AXIS_STATE_MOVING else 0
            frames.append(P.make_axis_status_frame(axis, state, 0, sensors, stage, position, flags, 0))
        return frames

    def tick(self):
        if self.pending is not None and time.monotonic() >= self.pending[1]:
            action = self.pending[0]
            self.pending = None
            if action == P.Action.X_TO_LP:
                self.x_at_lp = True
            elif action in (P.Action.X_TO_HOME, P.Action.RECOVER_X):
                self.x_at_lp = False
            elif action in (P.Action.Z_UP, P.Action.RECOVER_Z):
                self.z_down = False
            elif action == P.Action.Z_DOWN:
                self.z_down = True
            elif action == P.Action.GRIP_CLOSE:
                self.gripped = True
            elif action == P.Action.GRIP_OPEN:
                self.gripped = False
            elif action == P.Action.PICK:
                self.gripped, self.z_down = True, False
            elif action == P.Action.PLACE:
                self.gripped, self.z_down = False, False
            self.result(P.Result.DONE, action)
        for frame in self.axis_frames():
            self.send(frame)
        self.send(P.make_e84_status_frame(0x100, 0))
        self.send(P.make_status_frame(self.state, 1, 1, 0, self.fault))

    # ------------------------------------------------------------ commands
    def on_frame(self, msgid, payload, reserved):
        if msgid == P.MSG_MANUAL_MODE:
            action = P.MODE_ENTER if payload else P.MODE_EXIT
            if payload:
                self.state = P.STATE_MANUAL
            else:
                self.stop_all()
                self.state = 0
            self.result(P.Result.DONE, action)
        elif msgid == P.MSG_MANUAL_CMD:
            self.on_manual(payload, bool(reserved & P.MANUAL_FLAG_BYPASS))
        elif msgid == P.MSG_STOP:
            self.stop_all()
            print("<- STOP")
        elif msgid == P.MSG_COMMAND:
            self.send(P.make_frame(P.MSG_COMMAND_RESULT, 2, 0x0002 if self.state == P.STATE_MANUAL else 0x0200))
        elif msgid == P.MSG_LINK_TEST:
            self.send(P.make_frame(P.MSG_LINK_TEST, 0))

    def stop_all(self):
        if self.pending is not None:
            self.result(P.Result.FAILED, self.pending[0], 1, 0)
            self.pending = None
        self.armed = {P.AXIS_X: False, P.AXIS_Z: False}

    def on_manual(self, action, bypass):
        print(f"<- MANUAL {P.action_label(action)} bypass={bypass}")
        if action not in P.ACTION_INFO:
            self.result(P.Result.REJECTED, action, 0, 5)
            return
        if self.state != P.STATE_MANUAL:
            self.result(P.Result.REJECTED, action, 0, 1)
            return
        axis = P.ACTION_INFO[action][1]
        if action in P.STOP_ACTIONS:
            if self.pending is not None and P.ACTION_INFO[self.pending[0]][1] == axis:
                self.result(P.Result.FAILED, self.pending[0], 1, 0)
                self.pending = None
            self.armed[axis] = False
            self.result(P.Result.DONE, action)
            return
        if self.pending is not None:
            self.result(P.Result.REJECTED, action, 0, 2)
            return
        if action in P.ARM_ACTIONS:
            self.armed[axis] = True
            self.result(P.Result.ACCEPTED, action)
            self.result(P.Result.DONE, action)
            return
        if not self.armed[axis]:
            self.result(P.Result.REJECTED, action, 1, 3)
            return
        if action == P.Action.GRIP_CLOSE and self.gripped:
            self.result(P.Result.REJECTED, action, 6, 7)
            return
        self.result(P.Result.ACCEPTED, action)
        self.pending = (action, time.monotonic() + MOVE_SECONDS)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=5000)
    args = parser.parse_args()

    sock = socket.create_connection((args.host, args.port))
    sock.settimeout(0.2)
    fake = FakeJetson(sock)
    print(f"connected to {args.host}:{args.port}")
    buffer = bytearray()
    next_tick = time.monotonic()
    try:
        while True:
            try:
                data = sock.recv(256)
                if not data:
                    print("server closed")
                    return
                buffer.extend(data)
            except socket.timeout:
                pass
            while len(buffer) >= 14:
                frame = bytes(buffer[:14])
                del buffer[:14]
                if not P.check_crc(frame):
                    print("CRC error")
                    continue
                msgid, _length, payload, reserved, _crc = struct.unpack(">HIIHH", frame)
                fake.on_frame(msgid, payload, reserved)
            if time.monotonic() >= next_tick:
                next_tick += 0.2
                fake.tick()
    except KeyboardInterrupt:
        pass
    finally:
        sock.close()


if __name__ == "__main__":
    main()
