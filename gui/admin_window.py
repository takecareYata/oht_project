"""관리자 모드 화면: X/Z축과 집게를 하나씩 수동으로 움직인다.

메인 창(main.py) 안의 한 페이지로 들어간다 (새 창을 띄우지 않음).
메인 창이 TCP 연결을 소유하고, 이 화면은 send_frame 콜백으로만 송신한다.
수신 프레임은 메인 창이 해석해 on_* 메서드로 넘겨 준다.
"""
import time

from PyQt6.QtCore import Qt, QTimer
from PyQt6.QtGui import QKeySequence, QShortcut
from PyQt6.QtWidgets import (
    QCheckBox, QGridLayout, QGroupBox, QHBoxLayout, QLabel, QMessageBox,
    QPushButton, QSizePolicy, QTextEdit, QVBoxLayout, QWidget,
)

import protocol as P

STALE_SECONDS = 1.0          # 축 상태가 이 시간 넘게 안 오면 "응답 없음"
PENDING_TIMEOUT_SECONDS = 70  # DONE/FAILED가 이 시간 안에 안 오면 버튼 잠금을 푼다

LAMP_ON = "color: #2e7d32; font-size: 18px;"
LAMP_OFF = "color: #b0b0b0; font-size: 18px;"
RED_BUTTON = ("QPushButton { background: #c62828; color: white; font-weight: bold; "
              "font-size: 16px; padding: 10px; } QPushButton:disabled { background: #e0a0a0; }")


def button_style(color, background, size=15):
    """동작 종류별 버튼 색. 비활성일 때는 회색으로 확실히 구분한다."""
    return (f"QPushButton {{ color: {color}; background: {background}; border: 2px solid {color}; "
            f"border-radius: 6px; font-size: {size}px; font-weight: bold; padding: 6px; }}"
            f"QPushButton:hover {{ background: white; }}"
            f"QPushButton:pressed {{ background: {color}; color: white; }}"
            f"QPushButton:disabled {{ color: #a8a8a8; background: #f0f0f0; border: 2px solid #d6d6d6; }}")


MOVE_STYLE = button_style("#1565c0", "#e3f2fd", 17)    # 축 이동
GRIP_STYLE = button_style("#00695c", "#e0f2f1")        # 집게
SEQ_STYLE = button_style("#6a1b9a", "#f3e5f5")         # PICK / PLACE
ADMIN_STYLE = button_style("#424242", "#fafafa", 14)   # ARM / RECOVER
STOP_STYLE = ("QPushButton { color: white; background: #c62828; border: 2px solid #8e0000; "
              "border-radius: 6px; font-size: 15px; font-weight: bold; padding: 6px; }"
              "QPushButton:pressed { background: #8e0000; }"
              "QPushButton:disabled { color: #f5d5d5; background: #e0a0a0; border: 2px solid #e0a0a0; }")

# 버튼에 보이는 글자 (로그·안내 문구는 protocol.ACTION_INFO 이름을 그대로 쓴다)
BUTTON_TEXT = {
    P.Action.X_TO_HOME: "◀  HOME",
    P.Action.X_TO_LP: "LP  ▶",
    P.Action.Z_UP: "▲  Z 상승",
    P.Action.Z_DOWN: "▼  Z 하강",
    P.Action.GRIP_OPEN: "◀ ▶  집게 열기",
    P.Action.GRIP_CLOSE: "▶ ◀  집게 닫기",
    P.Action.STOP_X: "■  X STOP",
    P.Action.STOP_Z: "■  Z STOP",
}


class AxisPanel(QGroupBox):
    """한 축의 상태 표시 (상태, 오류, 센서 램프, 단계, 위치, 플래그)."""

    def __init__(self, axis, title):
        super().__init__(title)
        self.axis = axis
        self.status = None
        self.updated_at = 0.0
        grid = QGridLayout(self)
        self.state_label = QLabel("응답 없음")
        self.state_label.setStyleSheet("font-weight: bold;")
        self.fault_label = QLabel("-")
        self.fault_label.setWordWrap(True)
        self.stage_label = QLabel("-")
        self.position_label = QLabel("-")
        self.flags_label = QLabel("-")
        rows = [("상태", self.state_label), ("오류", self.fault_label), ("단계", self.stage_label),
                ("위치", self.position_label), ("링크", self.flags_label)]
        self.count_label = None
        if axis == P.AXIS_Z:
            # PC0 슬롯 스트립 카운트: clear/block 구간마다 1 (상단 = 1)
            self.count_label = QLabel("-")
            self.count_label.setStyleSheet("font-weight: bold; font-size: 15px; color: #1565c0;")
            rows.insert(4, ("카운트", self.count_label))
        for row, (name, widget) in enumerate(rows):
            grid.addWidget(QLabel(name + ":"), row, 0)
            grid.addWidget(widget, row, 1)
        self.sensor_lamps = []
        bits = P.SENSOR_BITS[axis]
        # 센서 램프는 한 줄 (Z: 상단/하단(판정), 스위치 L/R/L·R)
        sensor_row = QHBoxLayout()
        for mask, name in bits:
            lamp = QLabel("●")
            lamp.setStyleSheet(LAMP_OFF)
            sensor_row.addWidget(lamp)
            sensor_row.addWidget(QLabel(name))
            self.sensor_lamps.append((mask, lamp))
        sensor_row.addStretch(1)
        grid.addWidget(QLabel("센서:"), len(rows), 0)
        grid.addLayout(sensor_row, len(rows), 1)

    def set_status(self, status):
        self.status = status
        self.updated_at = time.monotonic()
        self.refresh()

    def fresh(self):
        return (self.status is not None and
                time.monotonic() - self.updated_at < STALE_SECONDS and
                (self.status["flags"] & P.AXIS_FLAG_FRESH) != 0)

    def armed(self):
        return self.fresh() and (self.status["flags"] & P.AXIS_FLAG_ARMED) != 0

    def moving(self):
        return self.fresh() and self.status["state"] == P.AXIS_STATE_MOVING

    def refresh(self):
        s = self.status
        if s is None or not self.fresh():
            self.state_label.setText("응답 없음")
            self.state_label.setStyleSheet("font-weight: bold; color: #808080;")
            for _mask, lamp in self.sensor_lamps:
                lamp.setStyleSheet(LAMP_OFF)
            if self.count_label is not None:
                self.count_label.setText("-")
            return
        state = P.AXIS_STATE_NAMES.get(s["state"], str(s["state"]))
        color = {P.AXIS_STATE_MOVING: "#1565c0", P.AXIS_STATE_FAULT: "#c62828"}.get(s["state"], "#2e7d32")
        self.state_label.setText(state + ("" if s["flags"] & P.AXIS_FLAG_ARMED else "  (ARM 안 됨)"))
        self.state_label.setStyleSheet(f"font-weight: bold; color: {color};")
        fault = P.DEVICE_ERRORS.get(s["fault"], f"코드 {s['fault']}")
        self.fault_label.setText(fault if s["fault"] else "없음")
        self.fault_label.setStyleSheet("color: #c62828;" if s["fault"] else "")
        self.stage_label.setText(P.STAGE_NAMES[self.axis].get(s["stage"], str(s["stage"])))
        self.position_label.setText(f"{s['position']}")
        if self.count_label is not None:
            count = P.z_strip_count(s["position"])
            self.count_label.setText(f"{count}  / 하단 {P.Z_DOWN_COUNT + 1}")
        flags = s["flags"]
        self.flags_label.setText(
            f"STM링크 {'OK' if flags & P.AXIS_FLAG_LINK else 'X'} / "
            f"heartbeat {'OK' if flags & P.AXIS_FLAG_HEARTBEAT else 'X'}")
        for mask, lamp in self.sensor_lamps:
            lamp.setStyleSheet(LAMP_ON if s["sensors"] & mask else LAMP_OFF)


class AdminWindow(QWidget):
    """메인 창 안에 들어가는 관리자 화면 (별도 창 아님)."""

    def __init__(self, send_frame, is_connected, parent=None, on_back=None):
        super().__init__(parent)
        self.send_frame = send_frame
        self.is_connected = is_connected
        self.central_state = None
        self.pending = None          # (action, sent_at)
        self._arm_queue = []         # 양축 ARM: X 완료 뒤 이어서 보낼 동작
        self.action_buttons = {}     # Action -> QPushButton

        layout = QVBoxLayout(self)

        # 메인 화면으로 돌아가기
        header = QHBoxLayout()
        if on_back is not None:
            back_btn = QPushButton("← 메인 화면")
            back_btn.clicked.connect(on_back)
            header.addWidget(back_btn)
        title = QLabel("관리자 모드 - 수동 조작")
        title.setStyleSheet("font-size: 16px; font-weight: bold; color: #e65100;")
        header.addWidget(title)
        header.addStretch(1)
        layout.addLayout(header)

        # 모드 표시와 진입/종료
        mode_box = QGroupBox("관리자 모드")
        mode_layout = QHBoxLayout(mode_box)
        self.mode_label = QLabel("중앙 상태: 미확인")
        self.mode_label.setStyleSheet("font-weight: bold;")
        self.enter_btn = QPushButton("관리자 모드 진입")
        self.enter_btn.clicked.connect(self.enter_manual)
        self.exit_btn = QPushButton("관리자 모드 종료")
        self.exit_btn.clicked.connect(self.exit_manual)
        self.bypass_check = QCheckBox("인터록 해제 (벤치 시험)")
        self.bypass_check.setChecked(True)
        self.bypass_check.setStyleSheet("color: #c62828; font-weight: bold;")
        self.bypass_check.setToolTip(
            "켜면 X/Z 상호 인터록 없이 동작합니다 (Z가 내려간 채 X 이동 가능 → 충돌 위험).\n"
            "끝 센서 정지, 타임아웃, 집게 접촉 판정은 그대로 동작합니다.")
        mode_layout.addWidget(self.mode_label, 1)
        mode_layout.addWidget(self.bypass_check)
        mode_layout.addWidget(self.enter_btn)
        mode_layout.addWidget(self.exit_btn)
        layout.addWidget(mode_box)

        # 전체 STOP / 전체 ARM (X 관리 박스 아래에 놓인다)
        self.stop_all_btn = QPushButton("■  전체 STOP  (ESC)")
        self.stop_all_btn.setStyleSheet(STOP_STYLE.replace("font-size: 15px", "font-size: 17px"))
        self.stop_all_btn.setMinimumHeight(56)
        self.stop_all_btn.clicked.connect(self.stop_all)
        QShortcut(QKeySequence(Qt.Key.Key_Escape), self, activated=self.on_escape)
        self.arm_all_btn = QPushButton("전체 ARM  (X → Z)")
        self.arm_all_btn.setStyleSheet(ADMIN_STYLE)
        self.arm_all_btn.setMinimumHeight(56)
        self.arm_all_btn.clicked.connect(self.arm_all)

        # 축 패널 + 버튼을 한 격자에 놓아 줄 높이를 맞춘다
        #   열 0 = X (절반), 열 1·2 = Z 이동 / 집게 (절반)
        #   줄 0: X 상태      | Z+집게 상태
        #   줄 1: X 이동      | Z 이동 ┐ 집게 ┐  (Z 이동·집게는 줄 1~2를 차지 →
        #   줄 2: X 관리      |        ┘      ┘   X 이동 + X 관리 높이와 같아짐)
        #   줄 3: 전체 STOP/ARM | Z 관리
        axes = QGridLayout()
        self.x_panel = AxisPanel(P.AXIS_X, "X축 (STM32②)")
        self.z_panel = AxisPanel(P.AXIS_Z, "Z축 + 집게 (STM32①)")
        axes.addWidget(self.x_panel, 0, 0)
        axes.addWidget(self.z_panel, 0, 1, 1, 2)
        axes.addWidget(self._x_move_box(), 1, 0)
        axes.addWidget(self._admin_box("X 관리", P.Action.ARM_X, P.Action.RECOVER_X, P.Action.STOP_X), 2, 0)
        axes.addWidget(self._z_move_box(), 1, 1, 2, 1)
        axes.addWidget(self._grip_box(), 1, 2, 2, 1)
        all_box = QGroupBox("전체 (X + Z)")
        all_row = QHBoxLayout(all_box)
        all_row.addWidget(self.arm_all_btn, 1)
        all_row.addWidget(self.stop_all_btn, 1)
        axes.addWidget(all_box, 3, 0)
        axes.addWidget(self._admin_box("Z 관리", P.Action.ARM_Z, P.Action.RECOVER_Z, P.Action.STOP_Z), 3, 1, 1, 2)
        axes.setColumnStretch(0, 3)
        axes.setColumnStretch(1, 1)
        axes.setColumnStretch(2, 2)
        # X 이동과 X 관리는 같은 높이
        axes.setRowStretch(1, 1)
        axes.setRowStretch(2, 1)
        layout.addLayout(axes)

        # E84
        e84_box = QGroupBox("E84 신호 (OHT 출력 / Load Port 출력)")
        e84_layout = QHBoxLayout(e84_box)
        self.e84_lamps = []
        for mask, name in P.E84_OUTPUTS + P.E84_INPUTS:
            lamp = QLabel("●")
            lamp.setStyleSheet(LAMP_OFF)
            e84_layout.addWidget(lamp)
            e84_layout.addWidget(QLabel(name))
            self.e84_lamps.append((mask, lamp))
        e84_layout.addStretch(1)
        layout.addWidget(e84_box)

        # 진행 상황과 로그
        self.pending_label = QLabel("실행 중인 동작: 없음")
        self.pending_label.setStyleSheet("font-weight: bold;")
        layout.addWidget(self.pending_label)
        self.log = QTextEdit()
        self.log.setReadOnly(True)
        layout.addWidget(self.log, 1)

        self.timer = QTimer(self)
        self.timer.timeout.connect(self.on_tick)
        self.timer.start(250)
        self.refresh_buttons()

    # ------------------------------------------------------------ layout helpers
    def _button(self, action, style, height):
        button = QPushButton(BUTTON_TEXT.get(action, P.ACTION_INFO[action][0]))
        button.setStyleSheet(style)
        button.setMinimumHeight(height)
        # 세로로 늘어나 격자 줄 높이를 꽉 채운다 (옆 박스와 높이가 맞게)
        button.setSizePolicy(QSizePolicy.Policy.Preferred, QSizePolicy.Policy.Expanding)
        button.clicked.connect(lambda _checked=False, a=action: self.send_action(a))
        self.action_buttons[action] = button
        return button

    def _admin_box(self, title, arm, recover, stop):
        # 축 관리: ARM / RECOVER / STOP (STOP은 빨간색으로 가장 넓게)
        box = QGroupBox(title)
        row = QHBoxLayout(box)
        row.addWidget(self._button(arm, ADMIN_STYLE, 44), 1)
        row.addWidget(self._button(recover, ADMIN_STYLE, 44), 1)
        row.addWidget(self._button(stop, STOP_STYLE, 44), 1)
        return box

    def _x_move_box(self):
        # X는 좌우 이동: HOME(왼쪽) ◀  ▶ LP(오른쪽)
        box = QGroupBox("X 이동")
        move = QHBoxLayout(box)
        move.addWidget(self._button(P.Action.X_TO_HOME, MOVE_STYLE, 44), 1)
        move.addWidget(self._button(P.Action.X_TO_LP, MOVE_STYLE, 44), 1)
        return box

    def _z_move_box(self):
        # Z는 상하 이동: 상승 버튼을 위, 하강 버튼을 아래에
        box = QGroupBox("Z 이동")
        move = QVBoxLayout(box)
        move.addWidget(self._button(P.Action.Z_UP, MOVE_STYLE, 44))
        move.addWidget(self._button(P.Action.Z_DOWN, MOVE_STYLE, 44))
        return box

    def _grip_box(self):
        # 집게: 열기/닫기 한 줄, 그 아래 자동 동작 PICK/PLACE
        box = QGroupBox("집게")
        grip = QGridLayout(box)
        grip.addWidget(self._button(P.Action.GRIP_OPEN, GRIP_STYLE, 44), 0, 0)
        grip.addWidget(self._button(P.Action.GRIP_CLOSE, GRIP_STYLE, 44), 0, 1)
        grip.addWidget(self._button(P.Action.PICK, SEQ_STYLE, 44), 1, 0)
        grip.addWidget(self._button(P.Action.PLACE, SEQ_STYLE, 44), 1, 1)
        return box

    def write_log(self, message):
        self.log.append(f"[{time.strftime('%H:%M:%S')}] {message}")

    # ------------------------------------------------------------ state helpers
    def manual(self):
        return self.central_state == P.STATE_MANUAL

    def panel(self, axis):
        return self.x_panel if axis == P.AXIS_X else self.z_panel

    def block_reason(self, action):
        """버튼을 막는 이유. None이면 누를 수 있음."""
        if not self.is_connected():
            return "Jetson이 연결되지 않음"
        if action in P.STOP_ACTIONS:
            return None
        if not self.manual():
            return "관리자 모드가 아님 (먼저 '관리자 모드 진입')"
        if self.pending is not None:
            return f"'{P.action_label(self.pending[0])}' 실행 중"
        panel = self.panel(P.ACTION_INFO[action][1])
        if not panel.fresh():
            return "축 응답 없음 (SPI / STM32 확인)"
        if action in P.ARM_ACTIONS:
            return None
        if not panel.armed():
            return None  # 누르면 GUI가 그 축 ARM을 먼저 보내고 이어서 동작을 보낸다
        if panel.moving():
            return "축이 동작 중"
        return None

    def refresh_buttons(self):
        connected = self.is_connected()
        for action, button in self.action_buttons.items():
            reason = self.block_reason(action)
            button.setEnabled(reason is None)
            tip = reason or ""
            if action == P.Action.GRIP_CLOSE and reason is None:
                tip = "부팅·STOP 뒤에는 '집게 열기'를 먼저 실행해야 닫을 수 있습니다."
            if action == P.Action.PLACE and reason is None:
                tip = "집게가 물건을 잡고 있을 때만 실행됩니다."
            button.setToolTip(tip)
        self.stop_all_btn.setEnabled(connected)
        self.enter_btn.setEnabled(connected and not self.manual())
        # 상태를 모를 때(STATUS 미수신)도 종료는 누를 수 있게: Jetson이 MANUAL에 남아 있을 수 있다
        self.exit_btn.setEnabled(connected and self.pending is None and
                                 (self.manual() or self.central_state is None))
        self.arm_all_btn.setEnabled(self.block_reason(P.Action.ARM_X) is None and
                                    self.block_reason(P.Action.ARM_Z) is None)
        state = P.STATE_NAMES.get(self.central_state, "미확인") if self.central_state is not None else "미확인"
        if self.manual():
            self.mode_label.setText(f"중앙 상태: {state}  — 관리자 모드 동작 중")
            self.mode_label.setStyleSheet("font-weight: bold; color: #e65100;")
        else:
            self.mode_label.setText(f"중앙 상태: {state}")
            self.mode_label.setStyleSheet("font-weight: bold;")

    # ------------------------------------------------------------ sending
    def _send(self, frame, text):
        if not self.is_connected():
            self.write_log("[ERROR] Jetson이 연결되지 않음")
            return False
        if not self.send_frame(frame, text):
            self.write_log(f"[ERROR] 송신 실패: {text}")
            return False
        self.write_log(f"[TX] {text}  ({frame.hex(' ').upper()})")
        return True

    def send_action(self, action, auto_arm=True):
        reason = self.block_reason(action)
        if reason is not None:
            self.write_log(f"[막힘] {P.ACTION_INFO[action][0]}: {reason}")
            return
        # STOP 등으로 ARM이 풀린 축: ARM을 먼저 보내고, ARM DONE 뒤 원래 동작을 이어서 보낸다.
        # (큐에서 꺼내 보내는 동작은 축 상태 갱신이 늦을 수 있으므로 다시 ARM하지 않는다)
        axis = P.ACTION_INFO[action][1]
        if (auto_arm and action not in P.ARM_ACTIONS and action not in P.STOP_ACTIONS
                and not self.panel(axis).armed()):
            self.write_log(f"[자동 ARM] {P.ACTION_INFO[action][0]} 전에 ARM을 먼저 실행합니다")
            self._arm_queue = [action]
            action = P.Action.ARM_X if axis == P.AXIS_X else P.Action.ARM_Z
        bypass = self.bypass_check.isChecked()
        label = P.ACTION_INFO[action][0] + ("  [인터록 해제]" if bypass else "")
        if self._send(P.make_manual_command(action, bypass), label):
            if action in P.STOP_ACTIONS:
                self.pending = None
            else:
                self.pending = (int(action), time.monotonic())
        self.refresh_buttons()

    def arm_all(self):
        # Jetson은 한 번에 동작 하나만 받으므로 X ARM 완료 뒤 Z ARM을 이어서 보낸다.
        self._arm_queue = [P.Action.ARM_Z]
        self.send_action(P.Action.ARM_X)

    def on_escape(self):
        # 같은 창의 메인 화면에 있을 때는 ESC로 STOP하지 않는다
        if self.isVisible():
            self.stop_all()

    def stop_all(self):
        if self._send(P.make_frame(P.MSG_STOP, 0), "전체 STOP"):
            self.pending = None
            self._arm_queue = []
        self.refresh_buttons()

    def enter_manual(self):
        bypass = self.bypass_check.isChecked()
        text = ("관리자 모드로 들어갑니다. 자동 운전(START)은 막히고,\n"
                "버튼으로 X/Z축과 집게를 하나씩 움직입니다.\n")
        if bypass:
            text += ("\n⚠ 인터록 해제가 켜져 있습니다. Z가 내려간 상태에서도 X가 움직일 수 있으니\n"
                     "기구 주변을 확인하고 언제든 ESC(전체 STOP)를 누를 수 있게 준비하세요.\n")
        if QMessageBox.question(self, "관리자 모드 진입", text + "\n진입할까요?") != QMessageBox.StandardButton.Yes:
            return
        self._send(P.make_manual_mode(True), "관리자 모드 진입 요청")

    def exit_manual(self):
        text = ("관리자 모드를 종료합니다. 축 위치가 바뀌었을 수 있으므로\n"
                "종료 후에는 메인 화면에서 RECOVER를 실행해야 START할 수 있습니다.\n\n종료할까요?")
        if QMessageBox.question(self, "관리자 모드 종료", text) != QMessageBox.StandardButton.Yes:
            return
        self._send(P.make_manual_mode(False), "관리자 모드 종료 요청")

    # ------------------------------------------------------------ receiving
    def on_connection_changed(self, connected):
        if not connected:
            self.central_state = None
            self.pending = None
            self.write_log("[TCP] Jetson 연결 끊김")
        self.refresh_buttons()

    def on_status(self, state, fault):
        if state != self.central_state:
            self.write_log(f"[STATE] 중앙 상태 {P.STATE_NAMES.get(state, state)}"
                           + (f", fault={P.FAULT_NAMES.get(fault, fault)}" if fault else ""))
        self.central_state = state
        if not self.manual():
            self.pending = None
        self.refresh_buttons()

    def on_axis_status(self, status):
        panel = self.panel(status["axis"]) if status["axis"] in (P.AXIS_X, P.AXIS_Z) else None
        if panel is not None:
            panel.set_status(status)
            self.refresh_buttons()

    def on_e84_status(self, inputs, outputs):
        signals = inputs | outputs
        for mask, lamp in self.e84_lamps:
            lamp.setStyleSheet(LAMP_ON if signals & mask else LAMP_OFF)

    def on_manual_result(self, payload):
        result, action, device_error, reason = P.unpack_manual_result(payload)
        name = P.RESULT_NAMES.get(result, f"결과 {result}")
        text = f"[{name}] {P.action_label(action)}"
        if reason:
            text += f" / 사유: {P.MANUAL_REASONS.get(reason, reason)}"
        if device_error:
            text += f" / STM32: {P.DEVICE_ERRORS.get(device_error, device_error)}"
        self.write_log(text)
        # Jetson은 상태가 바뀔 때만 STATUS를 보내므로, 모드 진입/종료 결과로 바로 반영한다
        if result == P.Result.DONE and action == P.MODE_ENTER:
            self.central_state = P.STATE_MANUAL
        elif result == P.Result.DONE and action == P.MODE_EXIT and self.central_state == P.STATE_MANUAL:
            self.central_state = 0  # INIT: START 전에 RECOVER 필요
        finished = result in (P.Result.REJECTED, P.Result.DONE, P.Result.FAILED)
        if finished and self.pending is not None and self.pending[0] == action:
            self.pending = None
            if result == P.Result.DONE and self._arm_queue:
                self.send_action(self._arm_queue.pop(0), auto_arm=False)
            elif result != P.Result.DONE:
                self._arm_queue = []
        # 사용자가 STOP으로 멈춘 동작(FAILED, STM32 오류 = STOP)은 오류가 아니므로 창을 띄우지 않는다
        stopped = result == P.Result.FAILED and device_error == 1 and not reason
        if stopped:
            self.write_log(f"[중단] {P.action_label(action)}: STOP으로 멈춤 "
                           "(다음 동작 버튼을 누르면 ARM을 먼저 자동 실행)")
        elif result in (P.Result.REJECTED, P.Result.FAILED) and action not in (P.MODE_ENTER, P.MODE_EXIT):
            QMessageBox.warning(self, "수동 동작 실패", text)
        self.refresh_buttons()

    def on_alarm(self, fault):
        self.write_log(f"[ALARM] {P.FAULT_NAMES.get(fault, fault)}")

    def on_tick(self):
        self.x_panel.refresh()
        self.z_panel.refresh()
        if self.pending is not None:
            action, sent_at = self.pending
            elapsed = time.monotonic() - sent_at
            if elapsed > PENDING_TIMEOUT_SECONDS:
                self.write_log(f"[경고] '{P.action_label(action)}' 완료 응답이 {PENDING_TIMEOUT_SECONDS}초 동안 "
                               "없어 버튼 잠금을 풉니다. 축 상태를 확인하세요.")
                self.pending = None
            else:
                self.pending_label.setText(f"실행 중인 동작: {P.action_label(action)}  ({elapsed:.1f}s)")
        if self.pending is None:
            self.pending_label.setText("실행 중인 동작: 없음")
        self.refresh_buttons()
