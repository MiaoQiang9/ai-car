"""Synchronize the local M2 diagnostic runner with a fresh S3 reset."""
import time


def wait_for_boot(port, clock=time.monotonic):
    port.dtr = False
    port.rts = True
    time.sleep(0.4)
    port.reset_input_buffer()
    port.rts = False
    start = clock()
    ready_at = None
    while clock() - start < 15:
        line = port.readline().decode("utf8", "replace").strip()
        now = clock()
        if line.startswith(("rst:", "ESP-ROM:")):
            ready_at = None
        if "HALT " in line or "panic" in line or "abort()" in line:
            raise RuntimeError("启动异常，请检查设备")
        # A stale ready line may precede this reset. M2 takes about 3.3 s.
        if line == "SPEECH_READY" and now - start >= 2:
            ready_at = now
        if ready_at is not None and now - ready_at >= 1.5:
            return start
    raise TimeoutError("未收到本次复位对应的 SPEECH_READY")
