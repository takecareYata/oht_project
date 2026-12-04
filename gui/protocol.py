"""GUI <-> Jetson TCP protocol (no Qt dependency, unit-testable).

Base frame (14 bytes, big-endian):
    msgid(2) | len(4) | payload(4) | reserved(2) | crc(2)
CRC = sum of every byte before the crc field, lower 16 bits.

Larger frames keep the same header/trailer and carry len bytes of payload:
    0x0013 STATUS       30 bytes (len 20 = 5 x u32)
    0x0041 AXIS_STATUS  42 bytes (len 32 = 8 x u32)
    0x0042 E84_STATUS   18 bytes (len 8  = 2 x u32)

The manual-mode messages (0x0030~0x0032, 0x0041, 0x0042) are specified in
../doc/jetson_manual_mode_prompt.md. Keep both in sync.
"""
import struct
from enum import IntEnum

# ---------------------------------------------------------------- message ids
MSG_LINK_TEST = 0x0000
MSG_COMMAND = 0x0010          # GUI -> Jetson: payload 1 START, 3 RECOVER
MSG_COMMAND_RESULT = 0x0011   # Jetson -> GUI: payload 1 ACCEPTED, 2 REJECTED (reserved = reason mask)
MSG_STATUS = 0x0013           # Jetson -> GUI: central FSM status
MSG_COMPLETE = 0x0015         # Jetson -> GUI: command completed
MSG_STOP = 0x0020             # GUI -> Jetson: stop both axes
MSG_MANUAL_CMD = 0x0030       # GUI -> Jetson: payload = Action, reserved = MANUAL_FLAG_*
MSG_MANUAL_RESULT = 0x0031    # Jetson -> GUI: payload = result|action|device_error|reason
MSG_MANUAL_MODE = 0x0032      # GUI -> Jetson: payload 1 = enter, 0 = exit
MSG_AXIS_STATUS = 0x0041      # Jetson -> GUI: per-axis detail, periodic
MSG_E84_STATUS = 0x0042       # Jetson -> GUI: E84 signals, periodic
MSG_ALARM = 0xFFFF            # Jetson -> GUI: payload = fault

BASE_SIZE = 14
FRAME_SIZES = {MSG_STATUS: 30, MSG_AXIS_STATUS: 42, MSG_E84_STATUS: 18}

COMMAND_START = 1
COMMAND_RECOVER = 3

MANUAL_FLAG_BYPASS = 0x0001   # reserved bit0 of MANUAL_CMD: skip the X/Z interlock


def frame_size(msgid):
    return FRAME_SIZES.get(msgid, BASE_SIZE)


def checksum(data):
    return sum(data) & 0xFFFF


def make_frame(msgid, payload=0, reserved=0):
    body = struct.pack(">HIIH", msgid, 4, payload & 0xFFFFFFFF, reserved & 0xFFFF)
    return body + struct.pack(">H", checksum(body))


def make_status_frame(state, x_axis, z_axis, e84, fault):
    body = struct.pack(">HI5IH", MSG_STATUS, 20, state, x_axis, z_axis, e84, fault, 0)
    return body + struct.pack(">H", checksum(body))


def check_crc(frame):
    return struct.unpack(">H", frame[-2:])[0] == checksum(frame[:-2])


# ---------------------------------------------------------------- central FSM
STATE_MANUAL = 15
STATE_NAMES = dict(enumerate([
    "INIT", "IDLE", "WAFER_PICKUP", "X_TRANSFER", "E84_PREPARE",
    "WAFER_HANDOVER", "E84_COMPLETE", "Z_RETURN", "COMPLETE", "FAULT",
    "STOPPING", "ARMING_Z", "ARMING_X", "RECOVER_Z", "RECOVER_X", "MANUAL"
]))
FAULT_NAMES = {0: "없음", 1: "인터록", 2: "SPI 통신", 4: "E84 타임아웃", 5: "STOP 요청"}
REJECT_REASONS = {
    0x0001: "중앙 fault가 남아 있음",
    0x0002: "중앙 상태가 IDLE 또는 COMPLETE가 아님",
    0x0004: "X축 ARM 미완료",
    0x0008: "Z축 ARM 미완료",
    0x0010: "X축 상태가 IDLE 또는 COMPLETE가 아님",
    0x0020: "Z축 상태가 IDLE 또는 COMPLETE가 아님",
    0x0040: "X축 heartbeat가 NORMAL이 아님 (미확인/유실)",
    0x0080: "Z축 heartbeat가 NORMAL이 아님 (미확인/유실)",
    0x0100: "현재 중앙 상태에서 RECOVER를 실행할 수 없음",
    0x0200: "지원하지 않는 명령",
}


def decode_rejection(mask):
    if mask == 0:
        return ["Jetson이 거절 사유를 보내지 않음"]
    reasons = [text for bit, text in REJECT_REASONS.items() if mask & bit]
    unknown = mask & ~sum(REJECT_REASONS)
    if unknown:
        reasons.append(f"정의되지 않은 사유 비트: 0x{unknown:04X}")
    return reasons


# ---------------------------------------------------------------- axes
AXIS_X = 1
AXIS_Z = 2
AXIS_NAMES = {AXIS_X: "X", AXIS_Z: "Z"}
AXIS_STATE_NAMES = {0: "UNKNOWN", 1: "IDLE", 2: "MOVING", 3: "COMPLETE", 4: "FAULT"}
AXIS_STATE_MOVING = 2
AXIS_STATE_FAULT = 4

AXIS_FLAG_ARMED = 0x01       # STM32 accepted ARM and has not stopped since
AXIS_FLAG_LINK = 0x02        # STM32 reports link OK (response byte9 bit7)
AXIS_FLAG_HEARTBEAT = 0x04   # Jetson heartbeat status NORMAL
AXIS_FLAG_FRESH = 0x08       # valid SPI response within the last 500 ms

# STM32 controlError_e (response receipt / fault bytes)
DEVICE_ERRORS = {
    0: "정상", 1: "STOP (정지됨 / ARM 안 됨)", 2: "LINK (통신 끊김)",
    3: "SENSOR (센서 모순·출발 센서 안 풀림·접점 고장)", 4: "TIMEOUT (이동 시간 초과)",
    5: "INTERLOCK (상대 축 조건)", 6: "GRIP (집게 접촉·열림 확인 실패)",
    7: "BUSY (동작 중)", 8: "COMMAND (잘못된 명령)", 9: "SEQUENCE (seq 오류)",
    10: "TRANSPORT (SPI 전송 오류)",
}

STAGE_NAMES = {
    AXIS_X: {0: "-", 1: "A(HOME)로 이동", 2: "B(LP)로 이동", 15: "부팅 직후"},
    AXIS_Z: {0: "-", 3: "단독 동작", 4: "PICK 하강", 5: "PICK 열기", 6: "PICK 닫기",
             7: "PICK 상승", 8: "PLACE 하강", 9: "PLACE 열기", 10: "PLACE 상승", 15: "부팅 직후"},
}

# Z slot strip (PC0): must equal CONFIG_Z_DOWN_COUNT in stm32_x_z/firmware/include/config.h.
# The firmware reports Z position as edges_from_top * 1000 / Z_DOWN_COUNT, so the GUI recovers the
# edge count from it. Displayed count = clear/block sections passed = edges + 1
# (top = 1, clear-block-clear = 3, bottom = Z_DOWN_COUNT + 1).
Z_DOWN_COUNT = 20


def z_strip_count(position):
    """Z position (0~1000) -> section count (top = 1)."""
    position = min(max(position, 0), 1000)
    return round(position * Z_DOWN_COUNT / 1000) + 1


# sensors byte (STM32 response byte 8)
SENSOR_BITS = {
    AXIS_X: [(0x01, "A (HOME)"), (0x02, "B (LP)")],
    # bit0/1 = 펌웨어가 판정한 상단/하단 위치(스트립 모드), bit4/5 = 리미트 스위치 왼쪽/오른쪽 실제 눌림
    # (bit4/5는 펌웨어 SENS_RAW=1 빌드 + bit4/5를 허용하는 Jetson일 때만 켜짐)
    AXIS_Z: [(0x01, "Z 상단(판정)"), (0x02, "Z 하단(판정)"),
             (0x10, "스위치 L"), (0x20, "스위치 R"), (0x04, "스위치 L/R")],
}


def parse_axis_status(frame):
    """42-byte AXIS_STATUS -> dict (raises ValueError on length mismatch)."""
    (_msgid, length, axis, state, fault, sensors, stage, position, flags, receipt,
     _reserved, _crc) = struct.unpack(">HI8IHH", frame)
    if length != 32:
        raise ValueError(f"AXIS_STATUS LEN 오류: {length}")
    if position >= 0x80000000:
        position -= 0x100000000
    return {
        "axis": axis, "state": state, "fault": fault, "sensors": sensors,
        "stage": stage, "position": position, "flags": flags, "receipt": receipt,
    }


def make_axis_status_frame(axis, state, fault, sensors, stage, position, flags, receipt):
    body = struct.pack(">HI8IH", MSG_AXIS_STATUS, 32, axis, state, fault, sensors, stage,
                       position & 0xFFFFFFFF, flags, receipt, 0)
    return body + struct.pack(">H", checksum(body))


# ---------------------------------------------------------------- E84
# Bit masks follow oht_controller/app/TSe84.h (TSe84_SIGNAL_*_MASK).
E84_OUTPUTS = [(0x01, "VALID"), (0x02, "CS_0"), (0x04, "TR_REQ"), (0x08, "BUSY"), (0x10, "COMPT")]
E84_INPUTS = [(0x20, "L_REQ"), (0x40, "READY"), (0x80, "U_REQ"), (0x100, "HO_AVBL"), (0x200, "ES")]


def parse_e84_status(frame):
    _msgid, length, inputs, outputs, _reserved, _crc = struct.unpack(">HIIIHH", frame)
    if length != 8:
        raise ValueError(f"E84_STATUS LEN 오류: {length}")
    return inputs, outputs


def make_e84_status_frame(inputs, outputs):
    body = struct.pack(">HIIIH", MSG_E84_STATUS, 8, inputs, outputs, 0)
    return body + struct.pack(">H", checksum(body))


# ---------------------------------------------------------------- manual mode
class Action(IntEnum):
    X_TO_LP = 1      # X_MOVE arg 1 (B, Load Port)
    X_TO_HOME = 2    # X_MOVE arg 0 (A, Home)
    Z_UP = 3         # STM32 cmd 32
    Z_DOWN = 4       # STM32 cmd 33
    GRIP_OPEN = 5    # STM32 cmd 34
    GRIP_CLOSE = 6   # STM32 cmd 35
    PICK = 7         # STM32 cmd 36
    PLACE = 8        # STM32 cmd 37
    ARM_X = 9
    ARM_Z = 10
    RECOVER_X = 11   # X to A (home search when not referenced)
    RECOVER_Z = 12   # Z to top
    STOP_X = 13
    STOP_Z = 14


ACTION_INFO = {
    Action.X_TO_LP: ("X HOME→LP", AXIS_X),
    Action.X_TO_HOME: ("X LP→HOME", AXIS_X),
    Action.Z_UP: ("Z 상승", AXIS_Z),
    Action.Z_DOWN: ("Z 하강", AXIS_Z),
    Action.GRIP_OPEN: ("집게 열기", AXIS_Z),
    Action.GRIP_CLOSE: ("집게 닫기", AXIS_Z),
    Action.PICK: ("PICK", AXIS_Z),
    Action.PLACE: ("PLACE", AXIS_Z),
    Action.ARM_X: ("X ARM", AXIS_X),
    Action.ARM_Z: ("Z ARM", AXIS_Z),
    Action.RECOVER_X: ("X RECOVER(→HOME)", AXIS_X),
    Action.RECOVER_Z: ("Z RECOVER(→상단)", AXIS_Z),
    Action.STOP_X: ("X STOP", AXIS_X),
    Action.STOP_Z: ("Z STOP", AXIS_Z),
}
ARM_ACTIONS = {Action.ARM_X, Action.ARM_Z}
STOP_ACTIONS = {Action.STOP_X, Action.STOP_Z}

# action field values used in MANUAL_RESULT for MANUAL_MODE answers
MODE_ENTER = 0xE0
MODE_EXIT = 0xE1


class Result(IntEnum):
    ACCEPTED = 1
    REJECTED = 2
    DONE = 3
    FAILED = 4


RESULT_NAMES = {1: "ACCEPTED", 2: "REJECTED", 3: "DONE", 4: "FAILED"}
MANUAL_REASONS = {
    0: "",
    1: "관리자 모드가 아님",
    2: "다른 수동 동작 실행 중",
    3: "축이 ARM 되지 않음",
    4: "축 통신 끊김 / heartbeat 이상",
    5: "지원하지 않는 동작",
    6: "자동 운전·복구 진행 중이라 모드 전환 불가",
    7: "STM32가 거부함 (device_error 참고)",
    8: "STM32 응답 시간 초과",
}


def make_manual_command(action, bypass):
    return make_frame(MSG_MANUAL_CMD, int(action), MANUAL_FLAG_BYPASS if bypass else 0)


def make_manual_mode(enter):
    return make_frame(MSG_MANUAL_MODE, 1 if enter else 0)


def pack_manual_result(result, action, device_error=0, reason=0):
    return ((result & 0xFF) << 24) | ((action & 0xFF) << 16) | ((device_error & 0xFF) << 8) | (reason & 0xFF)


def unpack_manual_result(payload):
    return (payload >> 24) & 0xFF, (payload >> 16) & 0xFF, (payload >> 8) & 0xFF, payload & 0xFF


def action_label(action):
    if action == MODE_ENTER:
        return "관리자 모드 진입"
    if action == MODE_EXIT:
        return "관리자 모드 종료"
    try:
        return ACTION_INFO[Action(action)][0]
    except (ValueError, KeyError):
        return f"동작 {action}"
