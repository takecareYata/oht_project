import struct
import sys
from datetime import datetime

from PyQt6.QtNetwork import QHostAddress, QTcpServer, QTcpSocket
from PyQt6.QtWidgets import (
    QApplication, QGroupBox, QHBoxLayout, QLabel, QLineEdit, QMainWindow,
    QMessageBox, QPushButton, QSpinBox, QStackedWidget, QTextEdit, QVBoxLayout, QWidget,
)

import protocol as P
from admin_window import AdminWindow

# 기존 함수 이름 유지 (외부 스크립트 호환)
FRAME_FORMAT = ">HIIHH"
FRAME_SIZE = struct.calcsize(FRAME_FORMAT)
STATE_NAMES = P.STATE_NAMES
AXIS_NAMES = P.AXIS_STATE_NAMES
FAULT_NAMES = P.FAULT_NAMES
decode_rejection = P.decode_rejection


def make_command_frame(msgid, payload):
    return P.make_frame(msgid, payload)


def make_test_frame():
    return P.make_frame(P.MSG_LINK_TEST, 0)


class OHTMonitor(QMainWindow):

    def __init__(self):
        super().__init__()

        self.setWindowTitle("OHT / LOAD PORT - TCP Server")
        self.resize(1000, 780)

        self.server = QTcpServer(self)
        self.client = None
        self.rx_buffer = bytearray()
        self.last_status_frame = None  # 같은 STATUS 반복은 로그 생략
        self.status_repeated = False

        self.server.newConnection.connect(self.on_new_connection)

        # 한 창 안에서 페이지 전환: 0 = 메인 화면, 1 = 관리자 화면
        self.pages = QStackedWidget()
        self.setCentralWidget(self.pages)
        central = QWidget()
        self.pages.addWidget(central)
        self.admin_window = AdminWindow(self.send_frame, self.is_connected, self, on_back=self.show_main_page)
        self.pages.addWidget(self.admin_window)
        layout = QVBoxLayout(central)

        # TCP 서버 설정
        network = QGroupBox("TCP Server Settings")
        net_layout = QHBoxLayout(network)

        self.ip_input = QLineEdit()
        self.ip_input.setText("10.10.15.12")          # 이 PC
        self.ip_input.setPlaceholderText("Local Server IP")

        self.port_input = QSpinBox()
        self.port_input.setRange(1, 65535)
        self.port_input.setValue(5000)

        self.jetson_ip_input = QLineEdit()
        self.jetson_ip_input.setText("10.10.15.41")   # 접속을 허용할 Jetson
        self.jetson_ip_input.setPlaceholderText("Allowed Jetson IP")

        self.start_btn = QPushButton("START SERVER")
        self.start_btn.clicked.connect(self.start_server)
        self.stop_btn = QPushButton("STOP SERVER")
        self.stop_btn.clicked.connect(self.stop_server)
        self.stop_btn.setEnabled(False)

        net_layout.addWidget(QLabel("Local IP:"))
        net_layout.addWidget(self.ip_input)
        net_layout.addWidget(QLabel("Local Port:"))
        net_layout.addWidget(self.port_input)
        net_layout.addWidget(QLabel("Jetson IP:"))
        net_layout.addWidget(self.jetson_ip_input)
        net_layout.addWidget(self.start_btn)
        net_layout.addWidget(self.stop_btn)
        layout.addWidget(network)

        # 연결 상태
        self.connection = QLabel("SERVER: STOPPED")
        layout.addWidget(self.connection)
        self.client_label = QLabel("Jetson: NOT CONNECTED")
        layout.addWidget(self.client_label)

        # 장치 상태 (AXIS_STATUS / E84_STATUS 수신 시 갱신)
        device_layout = QHBoxLayout()
        self.device_labels = {}
        for key, name in [(P.AXIS_X, "X Axis MCU"), (P.AXIS_Z, "Z Axis MCU"), ("lp", "Load Port MCU")]:
            group = QGroupBox(name)
            group_layout = QVBoxLayout(group)
            status_label = QLabel("Status: OFFLINE")
            position_label = QLabel("Position: --")
            group_layout.addWidget(status_label)
            group_layout.addWidget(position_label)
            device_layout.addWidget(group)
            self.device_labels[key] = (status_label, position_label)
        layout.addLayout(device_layout)

        # OHT 상태
        self.state_label = QLabel("Transfer State: IDLE")
        layout.addWidget(self.state_label)

        e84_group = QGroupBox("E84 PIO Status")
        e84_layout = QHBoxLayout(e84_group)
        self.e84_labels = {}
        for mask, signal in [(0x01, "VALID"), (0x40, "READY"), (0x08, "BUSY"), (0x10, "COMPT")]:
            label = QLabel(f"{signal}: OFF")
            e84_layout.addWidget(label)
            self.e84_labels[signal] = (mask, label)
        layout.addWidget(e84_group)

        # 장비 알람은 연결 표시와 별도로 유지
        self.active_fault = 0
        alarm_group = QGroupBox("장비 알람")
        alarm_layout = QHBoxLayout(alarm_group)
        self.alarm_lamp = QLabel("●")
        self.alarm_lamp.setStyleSheet("color: #808080; font-size: 30px;")
        self.alarm_text = QLabel("상태 미확인 — Jetson 상태 수신 대기")
        self.alarm_text.setWordWrap(True)
        alarm_layout.addWidget(self.alarm_lamp)
        alarm_layout.addWidget(self.alarm_text, 1)
        layout.addWidget(alarm_group)
        self.command_result_label = QLabel("명령 응답: 대기")
        self.command_result_label.setWordWrap(True)
        layout.addWidget(self.command_result_label)

        # 제어 버튼
        control_group = QGroupBox("OHT Control")
        control_layout = QHBoxLayout(control_group)
        for command in ["START", "STOP", "RECOVER"]:
            button = QPushButton(command)
            button.clicked.connect(lambda checked=False, cmd=command: self.send_command(cmd))
            control_layout.addWidget(button)
        admin_btn = QPushButton("관리자 모드")
        admin_btn.setStyleSheet("font-weight: bold; color: #e65100;")
        admin_btn.clicked.connect(self.open_admin_window)
        control_layout.addWidget(admin_btn)
        layout.addWidget(control_group)

        # TCP 테스트 버튼
        test_group = QGroupBox("TCP Frame Test")
        test_layout = QVBoxLayout(test_group)
        test_layout.addWidget(QLabel("MSG ID: 0x0000 | LEN: 4 | PAYLOAD: 0"))
        self.test_btn = QPushButton("SEND TEST 0x00")
        self.test_btn.setEnabled(False)
        self.test_btn.clicked.connect(self.send_test_frame)
        test_layout.addWidget(self.test_btn)
        layout.addWidget(test_group)

        # 로그
        self.log = QTextEdit()
        self.log.setReadOnly(True)
        layout.addWidget(self.log)

        self.write_log("OHT GUI TCP Server initialized.")

    # ------------------------------------------------------------ helpers
    def write_log(self, message):
        now = datetime.now().strftime("%H:%M:%S")
        self.log.append(f"[{now}] {message}")

    def is_connected(self):
        return self.client is not None and self.client.state() == QTcpSocket.SocketState.ConnectedState

    def send_frame(self, frame, description):
        """연결된 Jetson에 프레임을 보낸다. 성공하면 True."""
        if not self.is_connected():
            self.write_log("[ERROR] Jetson not connected")
            return False
        result = self.client.write(frame)
        if result == -1:
            self.write_log(f"[ERROR] {self.client.errorString()}")
            return False
        self.write_log(f"[TX] {description}")
        self.write_log(f"[TX HEX] {frame.hex(' ').upper()}")
        return True

    def notify_admin_connection(self):
        if self.admin_window is not None:
            self.admin_window.on_connection_changed(self.is_connected())

    def open_admin_window(self):
        self.pages.setCurrentWidget(self.admin_window)
        self.setWindowTitle("OHT / LOAD PORT - 관리자 모드")

    def show_main_page(self):
        self.pages.setCurrentIndex(0)
        self.setWindowTitle("OHT / LOAD PORT - TCP Server")

    # ------------------------------------------------------------ alarm
    def show_alarm(self, fault):
        # fault=0인 ALARM만으로는 기존 알람을 해제하지 않음
        if fault == 0:
            self.write_log("[ALARM] fault=0 수신 — 정상 STATUS 확인 대기")
            return
        self.active_fault = fault
        message = P.FAULT_NAMES.get(fault, "정의되지 않은 오류")
        self.alarm_lamp.setStyleSheet("color: #e53935; font-size: 30px;")
        self.alarm_text.setStyleSheet("color: #c62828; font-weight: bold;")
        self.alarm_text.setText(f"오류 {fault} (0x{fault:08X}): {message}")

    def update_alarm_status(self, state, fault):
        if fault != 0:
            self.show_alarm(fault)
        elif state in (1, 8, P.STATE_MANUAL):  # IDLE / COMPLETE / MANUAL, fault 없음
            if self.active_fault:
                self.write_log("[ALARM CLEAR] 정상 상태 및 fault=0 확인")
            self.active_fault = 0
            self.alarm_lamp.setStyleSheet("color: #2e7d32; font-size: 30px;")
            self.alarm_text.setStyleSheet("color: #2e7d32;")
            self.alarm_text.setText("정상 — 활성 오류 없음")
        elif state == 9 and not self.active_fault:
            self.alarm_lamp.setStyleSheet("color: #e53935; font-size: 30px;")
            self.alarm_text.setStyleSheet("color: #c62828;")
            self.alarm_text.setText("FAULT 상태 — 상세 오류 코드 미수신")

    def mark_alarm_unverified(self):
        # 연결 해제는 오류 해제가 아님. 기존 오류가 있으면 빨간 표시 유지.
        if self.active_fault:
            self.show_alarm(self.active_fault)
            self.alarm_text.setText(self.alarm_text.text() + " / 연결 변경 — 현재 상태 미확인")
        else:
            self.alarm_lamp.setStyleSheet("color: #808080; font-size: 30px;")
            self.alarm_text.setStyleSheet("color: #666666;")
            self.alarm_text.setText("상태 미확인 — Jetson 상태 수신 대기")

    # ------------------------------------------------------------ server
    def start_server(self):
        ip = self.ip_input.text().strip()
        port = self.port_input.value()
        address = QHostAddress()
        if not address.setAddress(ip):
            self.write_log("[ERROR] Invalid Local IP")
            return
        if not self.server.listen(address, port):
            self.write_log(f"[ERROR] {self.server.errorString()}")
            return
        self.connection.setText(f"SERVER: LISTENING {ip}:{port}")
        self.start_btn.setEnabled(False)
        self.stop_btn.setEnabled(True)
        # 서버 실행 중에는 설정 변경 불가
        self.ip_input.setEnabled(False)
        self.port_input.setEnabled(False)
        self.jetson_ip_input.setEnabled(False)
        self.write_log(f"[SERVER] Listening on {ip}:{port}")

    def stop_server(self):
        self.server.close()
        self.mark_alarm_unverified()
        if self.client is not None:
            self.client.abort()
            self.client = None
        self.rx_buffer.clear()
        self.last_status_frame = None  # 새 연결은 첫 STATUS를 다시 로그
        self.connection.setText("SERVER: STOPPED")
        self.client_label.setText("Jetson: NOT CONNECTED")
        self.test_btn.setEnabled(False)
        self.start_btn.setEnabled(True)
        self.stop_btn.setEnabled(False)
        self.ip_input.setEnabled(True)
        self.port_input.setEnabled(True)
        self.jetson_ip_input.setEnabled(True)
        self.set_devices_offline()
        self.notify_admin_connection()
        self.write_log("[SERVER] Stopped")

    def on_new_connection(self):
        while self.server.hasPendingConnections():
            socket = self.server.nextPendingConnection()
            # 허용된 Jetson IP만 연결
            allowed_ip = self.jetson_ip_input.text().strip()
            client_ip = socket.peerAddress().toString()
            if client_ip.startswith("::ffff:"):
                client_ip = client_ip[7:]
            if client_ip != allowed_ip:
                self.write_log(f"[TCP] Rejected client: {client_ip}")
                socket.abort()
                socket.deleteLater()
                continue
            if self.client is not None:
                # 동시 접속 1개만 허용
                socket.abort()
                socket.deleteLater()
                self.write_log("[SERVER] Extra connection rejected")
                continue

            self.client = socket
            self.mark_alarm_unverified()
            self.rx_buffer.clear()
            self.last_status_frame = None  # 새 연결은 첫 STATUS를 다시 로그
            socket.readyRead.connect(lambda s=socket: self.on_received(s))
            socket.disconnected.connect(lambda s=socket: self.on_disconnected(s))
            ip = socket.peerAddress().toString()
            port = socket.peerPort()
            self.client_label.setText(f"Jetson: CONNECTED ({ip}:{port})")
            self.test_btn.setEnabled(True)
            self.notify_admin_connection()
            self.write_log(f"[TCP] Client connected: {ip}:{port}")
            # GUI를 껐다 켜도 Jetson은 이전 관리자 모드(MANUAL)에 남아 있다.
            # 새 연결마다 해제해 RECOVER/START가 막히지 않게 한다 (MANUAL이 아니면 Jetson이 무시).
            self.send_frame(P.make_manual_mode(False), "연결 시 이전 관리자 모드 해제")

    def on_disconnected(self, socket):
        if socket is not self.client:
            return
        self.mark_alarm_unverified()
        self.write_log("[TCP] Client disconnected")
        self.client_label.setText("Jetson: NOT CONNECTED")
        self.test_btn.setEnabled(False)
        self.rx_buffer.clear()
        self.last_status_frame = None  # 새 연결은 첫 STATUS를 다시 로그
        self.client = None
        socket.deleteLater()
        self.set_devices_offline()
        self.notify_admin_connection()

    # ------------------------------------------------------------ device panels
    def set_devices_offline(self):
        for status_label, position_label in self.device_labels.values():
            status_label.setText("Status: OFFLINE")
            position_label.setText("Position: --")

    def update_axis_panel(self, status):
        labels = self.device_labels.get(status["axis"])
        if labels is None:
            return
        status_label, position_label = labels
        state = P.AXIS_STATE_NAMES.get(status["state"], status["state"])
        armed = "ARMED" if status["flags"] & P.AXIS_FLAG_ARMED else "NOT ARMED"
        text = f"Status: {state} / {armed}"
        if status["fault"]:
            text += f" / {P.DEVICE_ERRORS.get(status['fault'], status['fault'])}"
        if not status["flags"] & P.AXIS_FLAG_FRESH:
            text = "Status: NO RESPONSE"
        status_label.setText(text)
        position_label.setText(f"Position: {status['position']}")

    def update_e84_panel(self, inputs, outputs):
        signals = inputs | outputs
        for signal, (mask, label) in self.e84_labels.items():
            label.setText(f"{signal}: {'ON' if signals & mask else 'OFF'}")
        lp_status, lp_detail = self.device_labels["lp"]
        ho_avbl = "HO_AVBL ON" if inputs & 0x100 else "HO_AVBL OFF"
        es = "ES ON" if inputs & 0x200 else "ES OFF"
        lp_status.setText(f"Status: {ho_avbl} / {es}")
        lp_detail.setText(f"E84 in=0x{inputs:03X} out=0x{outputs:03X}")

    # ------------------------------------------------------------ receive
    def send_test_frame(self):
        frame = make_test_frame()
        if self.send_frame(frame, "MSG ID: 0x0000"):
            self.write_log(f"[TX] Queued: {len(frame)} bytes")

    def on_received(self, socket):
        if socket is not self.client:
            return
        data = bytes(socket.readAll())
        if not data:
            return
        self.rx_buffer.extend(data)

        while len(self.rx_buffer) >= 2:
            msgid = struct.unpack(">H", self.rx_buffer[:2])[0]
            frame_size = P.frame_size(msgid)
            if len(self.rx_buffer) < frame_size:
                break
            frame = bytes(self.rx_buffer[:frame_size])
            del self.rx_buffer[:frame_size]

            # 주기 상태 프레임은 로그를 남기지 않는다 (초당 여러 개)
            periodic = msgid in (P.MSG_AXIS_STATUS, P.MSG_E84_STATUS)
            # STATUS는 Jetson이 주기적으로 보내므로 직전과 똑같으면 로그 생략 (화면 갱신은 계속)
            self.status_repeated = msgid == P.MSG_STATUS and frame == self.last_status_frame
            if msgid == P.MSG_STATUS:
                self.last_status_frame = frame
            if not periodic and not self.status_repeated:
                self.write_log(f"[RX HEX] {frame.hex(' ').upper()}")
            if not P.check_crc(frame):
                self.write_log(f"[RX ERROR] CRC mismatch (msgid 0x{msgid:04X})")
                continue
            try:
                self.handle_frame(msgid, frame)
            except (ValueError, struct.error) as error:
                self.write_log(f"[RX ERROR] {error}")

    def handle_frame(self, msgid, frame):
        if msgid == P.MSG_STATUS:
            _, length, state, x_axis, z_axis, e84, fault, _reserved, _crc = struct.unpack(">H I 5I H H", frame)
            if length != 20:
                raise ValueError(f"STATUS LEN 오류: {length}")
            self.update_alarm_status(state, fault)
            self.state_label.setText(f"Transfer State: {P.STATE_NAMES.get(state, state)}")
            if not self.status_repeated:
                self.write_log(
                    f"[상태 해석] 중앙={P.STATE_NAMES.get(state, state)}, "
                    f"X={P.AXIS_STATE_NAMES.get(x_axis, x_axis)}, Z={P.AXIS_STATE_NAMES.get(z_axis, z_axis)}, "
                    f"E84={e84}, fault={P.FAULT_NAMES.get(fault, fault)}")
            if self.admin_window is not None:
                self.admin_window.on_status(state, fault)
            return
        if msgid == P.MSG_AXIS_STATUS:
            status = P.parse_axis_status(frame)
            self.update_axis_panel(status)
            if self.admin_window is not None:
                self.admin_window.on_axis_status(status)
            return
        if msgid == P.MSG_E84_STATUS:
            inputs, outputs = P.parse_e84_status(frame)
            self.update_e84_panel(inputs, outputs)
            if self.admin_window is not None:
                self.admin_window.on_e84_status(inputs, outputs)
            return

        msgid, length, payload, reserved, _crc = struct.unpack(FRAME_FORMAT, frame)
        if length != 4:
            raise ValueError(f"LEN 오류: {length}")
        self.write_log(f"[RX] MSGID=0x{msgid:04X}, LEN={length}, PAYLOAD={payload}")

        if msgid == P.MSG_COMMAND_RESULT:
            if payload == 1:
                self.command_result_label.setText("명령 응답: ACCEPTED / 요청 수락")
                self.write_log("[COMMAND] ACCEPTED")
            elif payload == 2:
                self.write_log(f"[COMMAND] REJECTED / 사유=0x{reserved:04X}")
                reasons = P.decode_rejection(reserved)
                self.command_result_label.setText("명령 거절: " + " / ".join(reasons))
                for reason in reasons:
                    self.write_log(f"[REASON] {reason}")
            else:
                self.write_log(f"[COMMAND] RESULT={payload}")
        elif msgid == P.MSG_COMPLETE:
            self.write_log(f"[COMPLETE] command={payload}")
        elif msgid == P.MSG_MANUAL_RESULT:
            result, action, device_error, reason = P.unpack_manual_result(payload)
            self.write_log(f"[MANUAL] {P.RESULT_NAMES.get(result, result)} {P.action_label(action)}"
                           f" dev={device_error} reason={reason}")
            if self.admin_window is not None:
                self.admin_window.on_manual_result(payload)
        elif msgid == P.MSG_ALARM:
            self.show_alarm(payload)
            self.write_log(f"[ALARM] fault={payload}: {P.FAULT_NAMES.get(payload, '정의되지 않은 오류')}")
            if self.admin_window is not None:
                self.admin_window.on_alarm(payload)
        elif msgid == P.MSG_LINK_TEST:
            self.write_log("[LINK TEST] Response received")

    # ------------------------------------------------------------ commands
    def send_command(self, command):
        if command == "START":
            frame = make_command_frame(P.MSG_COMMAND, P.COMMAND_START)
        elif command == "STOP":
            frame = make_command_frame(P.MSG_STOP, 0)
        elif command == "RECOVER":
            if not self.is_connected():
                self.write_log("[ERROR] Jetson not connected")
                return
            answer = QMessageBox.question(
                self,
                "RECOVER 실행",
                "원점 복구와 오류 해제를 실행합니다.\n"
                "양축 STOP → ARM Z/X → RECOVER Z/X 순서로 실제 이동합니다.\n"
                "관리자 모드가 켜져 있으면 먼저 종료합니다.\n"
                "복구 이동을 실행할까요?",
                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                QMessageBox.StandardButton.No,
            )
            if answer != QMessageBox.StandardButton.Yes:
                return
            # MANUAL 중 RECOVER는 Jetson이 거절(0x0100)하므로 모드 종료를 먼저 보낸다.
            # Jetson은 TCP 수신 순서대로 처리하므로 종료(→INIT) 뒤 RECOVER가 접수된다.
            if not self.send_frame(P.make_manual_mode(False), "RECOVER 전 관리자 모드 해제"):
                return
            frame = make_command_frame(P.MSG_COMMAND, P.COMMAND_RECOVER)
            self.write_log("[RECOVER] 복구 요청 — ACCEPTED는 복구 완료가 아닙니다.")
        else:
            self.write_log(f"[INFO] {command} not implemented")
            return
        self.send_frame(frame, command)

    def closeEvent(self, event):
        self.stop_server()
        super().closeEvent(event)


if __name__ == "__main__":
    app = QApplication(sys.argv)
    window = OHTMonitor()
    window.show()
    sys.exit(app.exec())
