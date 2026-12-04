# gui

OHT / Load Port TCP server GUI (PyQt6). The Jetson connects to it as a TCP client.

## Run

```powershell
py -m pip install PyQt6      # once
cd gui
py .\main.py
```

Defaults: local IP 10.10.15.12, port 5000, allowed Jetson IP 10.10.15.41.

## Files

| File | Purpose |
|---|---|
| `main.py` | Main window: server settings, START/STOP/RECOVER, alarm, device panels, **관리자 모드** button |
| `admin_window.py` | Admin (manual) page, shown inside the main window (no separate window): X HOME↔LP, Z up/down, gripper open/close, PICK/PLACE, ARM/RECOVER/STOP per axis, ESC = STOP all |
| `protocol.py` | TCP frame definitions shared by all files (no Qt dependency) |
| `fake_jetson.py` | Jetson simulator for testing the GUI without hardware |
| `test_protocol.py` | Unit tests for `protocol.py` |

The full protocol spec (MANUAL_CMD 0x0030, MANUAL_RESULT 0x0031, MANUAL_MODE 0x0032,
AXIS_STATUS 0x0041, E84_STATUS 0x0042) is in `../doc/jetson_manual_mode_prompt.md`.

## Test without a Jetson

1. In the GUI set Local IP and Jetson IP to `127.0.0.1`, then START SERVER.
2. `py .\fake_jetson.py --host 127.0.0.1 --port 5000`
3. Open 관리자 모드 → 관리자 모드 진입 → 양축 ARM → try the buttons.

Unit tests: `py .\test_protocol.py`
