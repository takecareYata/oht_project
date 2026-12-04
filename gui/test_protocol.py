"""Pure-Python tests for gui/protocol.py (no Qt needed): py gui\\test_protocol.py"""
import struct
import unittest

import protocol as P


class FrameTest(unittest.TestCase):
    def test_base_frame_layout(self):
        frame = P.make_frame(P.MSG_MANUAL_CMD, 3, 1)
        self.assertEqual(len(frame), 14)
        self.assertEqual(frame[:12].hex(), "0030" "00000004" "00000003" "0001")
        self.assertTrue(P.check_crc(frame))
        self.assertEqual(struct.unpack(">H", frame[12:])[0], sum(frame[:12]))

    def test_crc_detects_corruption(self):
        frame = bytearray(P.make_frame(P.MSG_STOP, 0))
        frame[5] ^= 0x01
        self.assertFalse(P.check_crc(bytes(frame)))

    def test_frame_sizes(self):
        self.assertEqual(P.frame_size(P.MSG_STATUS), 30)
        self.assertEqual(P.frame_size(P.MSG_AXIS_STATUS), 42)
        self.assertEqual(P.frame_size(P.MSG_E84_STATUS), 18)
        self.assertEqual(P.frame_size(P.MSG_MANUAL_RESULT), 14)
        self.assertEqual(len(P.make_status_frame(15, 1, 1, 0, 0)), 30)


class AxisStatusTest(unittest.TestCase):
    def test_round_trip_negative_position(self):
        frame = P.make_axis_status_frame(P.AXIS_Z, 2, 0, 0x05, 3, -120, 0x0F, 7)
        self.assertEqual(len(frame), 42)
        self.assertTrue(P.check_crc(frame))
        status = P.parse_axis_status(frame)
        self.assertEqual(status, {"axis": 2, "state": 2, "fault": 0, "sensors": 5,
                                  "stage": 3, "position": -120, "flags": 15, "receipt": 7})

    def test_bad_length(self):
        body = struct.pack(">HI8IH", P.MSG_AXIS_STATUS, 31, *([0] * 8), 0)
        with self.assertRaises(ValueError):
            P.parse_axis_status(body + struct.pack(">H", P.checksum(body)))

    def test_z_strip_count(self):
        # firmware: position = edges * 1000 / CONFIG_Z_DOWN_COUNT (integer division)
        for edges in range(P.Z_DOWN_COUNT + 1):
            position = edges * 1000 // P.Z_DOWN_COUNT
            self.assertEqual(P.z_strip_count(position), edges + 1)
        self.assertEqual(P.z_strip_count(0), 1)                        # top
        self.assertEqual(P.z_strip_count(2 * 1000 // P.Z_DOWN_COUNT), 3)  # clear-block-clear

    def test_e84_round_trip(self):
        frame = P.make_e84_status_frame(0x340, 0x0D)
        self.assertEqual(len(frame), 18)
        self.assertEqual(P.parse_e84_status(frame), (0x340, 0x0D))


class ManualTest(unittest.TestCase):
    def test_manual_command(self):
        frame = P.make_manual_command(P.Action.X_TO_LP, True)
        msgid, length, payload, reserved, _ = struct.unpack(">HIIHH", frame)
        self.assertEqual((msgid, length, payload, reserved), (0x30, 4, 1, 1))
        frame = P.make_manual_command(P.Action.GRIP_CLOSE, False)
        self.assertEqual(struct.unpack(">HIIHH", frame)[2:4], (6, 0))

    def test_manual_mode(self):
        self.assertEqual(struct.unpack(">HIIHH", P.make_manual_mode(True))[:3], (0x32, 4, 1))
        self.assertEqual(struct.unpack(">HIIHH", P.make_manual_mode(False))[2], 0)

    def test_result_pack(self):
        payload = P.pack_manual_result(P.Result.REJECTED, P.Action.Z_DOWN, 5, 7)
        self.assertEqual(payload, 0x02040507)
        self.assertEqual(P.unpack_manual_result(payload), (2, 4, 5, 7))

    def test_every_action_has_info(self):
        for action in P.Action:
            self.assertIn(action, P.ACTION_INFO)
            self.assertTrue(P.action_label(action))
        self.assertIn("진입", P.action_label(P.MODE_ENTER))

    def test_rejection_decode(self):
        self.assertEqual(len(P.decode_rejection(0x0005)), 2)
        self.assertIn("정의되지 않은", P.decode_rejection(0x8000)[0])
        self.assertEqual(P.STATE_NAMES[P.STATE_MANUAL], "MANUAL")


if __name__ == "__main__":
    unittest.main()
