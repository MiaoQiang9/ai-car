"""Guided offline command checks. Persist classifications only, never serial logs."""
import argparse
import csv
from collections import Counter
from pathlib import Path
import random
import time

WORDS = {1: "前进", 2: "后退", 3: "左转", 4: "右转", 5: "停止"}
CODES = {1: "FORWARD", 2: "BACKWARD", 3: "LEFT", 4: "RIGHT", 5: "STOP"}
EVENTS = {f"CMD {i} {code}": i for i, code in CODES.items()}


def read_event(port):
    line = port.readline().decode("utf-8", "replace").strip()
    if line in EVENTS:
        return EVENTS[line]
    if line.startswith(("CMD ", "AI_CAR_READY", "SPEECH_READY", "rst:")) or "HALT " in line:
        raise RuntimeError("异常命令、设备重启或采集失败，请先检查串口。")
    if line in {"WAKE", "TIMEOUT", "REJECT"}:
        return line
    return None


def classify(expected, events):
    commands = [e for e in events if isinstance(e, int)]
    if len(commands) > 1:
        return "duplicate"
    if "WAKE" not in events:
        return "unexpected" if commands else "no_wake"
    if not commands:
        return "miss"
    if events != ["WAKE", commands[0]]:
        return "unexpected"
    return "correct" if commands[0] == expected else "wrong"


def trial(port, expected):
    input(f"回车开始，随后说“小车小车”，看到 WAKE 后说“{WORDS[expected]}”")
    port.reset_input_buffer()
    events = []
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        e = read_event(port)
        if e is None:
            continue
        events.append(e)
        if e == "WAKE":
            print("WAKE →", WORDS[expected], flush=True)
            if len(events) == 1:
                deadline = time.monotonic() + 12
        else:
            deadline = min(deadline, time.monotonic() + 0.8)
    if events == ["WAKE"]:
        raise RuntimeError("唤醒后未收到结束事件，检查设备及串口。")
    return events


def continuous_trial(port):
    input("回车后只说一次“小车小车”，按提示逐条说口令。")
    port.reset_input_buffer()
    events = []
    for expected in ["WAKE", 1, 3, 4, 2, 5, "TIMEOUT"]:
        if isinstance(expected, int):
            print("请说", WORDS[expected], flush=True)
        elif expected == "TIMEOUT":
            print("请保持安静，等待自动待机。", flush=True)
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            event = read_event(port)
            if event is not None:
                events.append(event)
                if event != expected:
                    return events, "unexpected"
                break
        else:
            return events, "missing"
    return events, "correct"


def series_trial(port, plan, record, *, prompt=True):
    if prompt:
        input("按回车后说一次“小车小车”，等屏幕提示再逐条说。")
    port.reset_input_buffer()
    for expected in [None, *plan, "TIMEOUT"]:
        if expected == "TIMEOUT":
            print("保持安静，等待自动待机。", flush=True)
        elif expected is not None:
            print("请说 →", WORDS[expected], flush=True)
        else:
            print("请说 → 小车小车", flush=True)
        deadline = time.monotonic() + 13
        hard_limit = deadline + 47
        event = None
        while time.monotonic() < deadline:
            event = read_event(port)
            if expected is None and event == "TIMEOUT":
                # A previous session may expire while awaiting a new wake.
                event = None
                continue
            if expected == "TIMEOUT" and event not in (None, "TIMEOUT"):
                record("TIMEOUT", event, "unexpected")
                print("额外事件已记录 →", WORDS.get(event, event), "请继续保持安静。", flush=True)
                if isinstance(event, int) or event == "WAKE":
                    deadline = min(hard_limit, time.monotonic() + 13)
                event = None
                continue
            if event is not None:
                break
        if event is None:
            if expected is None:
                print("未唤醒，重试本轮。")
                return False
            raise RuntimeError("未收到预期事件，请检查唤醒、串口和设备状态。本轮不计为完整轮次。")
        if expected is None:
            if event != "WAKE":
                raise RuntimeError(f"唤醒前收到异常事件 {event}")
        elif expected != "TIMEOUT":
            if isinstance(event, int):
                result = "correct" if event == expected else "wrong"
            else:
                result = "unexpected" if event == "WAKE" else "miss"
            record(expected, event, result)
            print("收到", WORDS.get(event, event), result, flush=True)
            if event == "TIMEOUT":
                print("已待机，重新唤醒后继续本轮剩余口令。")
                return False
    return True


def wake_once_trial(port):
    """One prompt, no retries. Keep monitoring a wake until automatic standby."""
    while port.in_waiting:
        if read_event(port) is not None:
            raise RuntimeError("提示前有意外事件，请核对设备状态。")
    print("请只说一遍“小车小车”，随后安静，不要补说。", flush=True)
    deadline = time.monotonic() + 5
    events = []
    while time.monotonic() < deadline:
        e = read_event(port)
        if e is None:
            continue
        events.append(e)
        if e == "WAKE" and len(events) == 1:
            print("收到唤醒，保持安静，等待自动待机。", flush=True)
            deadline = time.monotonic() + 13
        elif e == "TIMEOUT" and events == ["WAKE", "TIMEOUT"]:
            return events, "correct"
        else:
            return events, "unexpected"
    if events:
        return events, "unexpected"
    # Do not credit a late response to the next prompt.
    guard = time.monotonic() + 2
    while time.monotonic() < guard:
        e = read_event(port)
        if e is not None:
            return [e], "unexpected"
    return [], "no_wake"


def run(port, output, rounds, noise_seconds, continuous=False, series=False, noise_only=False,
        wake_once=False):
    if series or noise_only or wake_once:
        input("确认板端离线、未接车。按回车开始非指令观察，先不要说唤醒词。" if noise_only else
              "确认板端离线、未接车，距麦克风约半米。按一次回车，看到“请说”再开口。")
        print("正在复位开发板，请稍等……", flush=True)
        port.dtr = False
        port.rts = True
        time.sleep(0.15)
    else:
        input("确认板端已断网、未接车。回车后按一次板上的 RESET，等待 SPEECH_READY。")
    port.reset_input_buffer()
    if series or noise_only or wake_once:
        port.rts = False
    limit = time.monotonic() + 30
    while time.monotonic() < limit:
        line = port.readline().decode("utf-8", "replace").strip()
        if line == "SPEECH_READY":
            print("SPEECH_READY  语音模型已就绪。", flush=True)
            break
        if "HALT " in line:
            raise RuntimeError("设备初始化失败，请检查配置。")
    else:
        raise RuntimeError("30 秒内未看到 SPEECH_READY。")
    plan = [] if noise_only else list(WORDS) * rounds
    random.shuffle(plan)
    stats = {k: Counter() for k in WORDS}
    with output.open("x", newline="", encoding="utf-8-sig") as f:
        writer = csv.writer(f)
        writer.writerow(["trial", "expected", "events", "result"])
        f.flush()
        if wake_once:
            totals = Counter()
            for i in range(1, rounds + 1):
                print(f"第 {i}/{rounds} 轮")
                events, result = wake_once_trial(port)
                writer.writerow([i, "WAKE TIMEOUT", " ".join(map(str, events)), result])
                f.flush()
                totals[result] += 1
                if result == "unexpected":
                    print("出现异常事件或未按时待机，停止测试。", events)
                    break
                print("本轮通过" if result == "correct" else "未唤醒，已计入本轮。")
            print("单次提示结果", dict(totals))
            return
        if continuous:
            events, result = continuous_trial(port)
            writer.writerow([1, "WAKE 1 3 4 2 5 TIMEOUT", " ".join(map(str, events)), result])
            print(result, events)
            return
        if series:
            first = True
            extras = Counter()
            for group in range(1, rounds + 1):
                order = list(WORDS)
                random.shuffle(order)
                print(f"第 {group}/{rounds} 轮")

                def record(expected, event, result):
                    if expected == "TIMEOUT":
                        extras[WORDS.get(event, event)] += 1
                    else:
                        order.remove(expected)
                        stats[expected][result] += 1
                    writer.writerow([group, CODES.get(expected, expected), event, result])
                    f.flush()

                while order:
                    before = len(order)
                    completed = series_trial(port, order.copy(), record, prompt=not first)
                    first = False
                    if not completed and before == len(order):
                        writer.writerow([group, "WAKE", "", "no_wake"])
                        f.flush()
            print("待机前额外事件（单独统计）", dict(extras))
            plan = []
        for index, expected in enumerate(plan, 1):
            print(f"[{index}/{len(plan)}]", end=" ")
            events = trial(port, expected)
            result = classify(expected, events)
            stats[expected][result] += 1
            writer.writerow([index, CODES[expected], " ".join(map(str, events)), result])
            f.flush()
            print(result, events)
        if not noise_only:
            for k, counts in stats.items():
                print(WORDS[k], dict(counts))
        if noise_seconds:
            if not noise_only:
                input("回车开始非指令观察。")
                port.reset_input_buffer()
            print(f"正在观察 {noise_seconds} 秒，可正常交谈，不说唤醒词。", flush=True)
            limit = time.monotonic() + noise_seconds
            noise = Counter()
            while time.monotonic() < limit:
                e = read_event(port)
                if e is not None:
                    noise[e] += 1
            writer.writerow(["noise", noise_seconds, str(dict(noise)), "observed"])
            f.flush()
            print("非指令事件", dict(noise))
            if series or noise_only:
                input("观察结束。准备好后按回车，看到提示再说唤醒词。")
                # Discard late wakes without hiding a reset during the pause.
                while port.in_waiting:
                    read_event(port)
                print("请说 → 小车小车（20 秒内）", flush=True)
                limit = time.monotonic() + 20
                while time.monotonic() < limit:
                    if read_event(port) == "WAKE":
                        print("已收到 WAKE，测试结束。")
                        writer.writerow(["online", "WAKE", "WAKE", "verified"])
                        break
                else:
                    writer.writerow(["online", "WAKE", "", "unverified"])
                    print("未收到 WAKE，非指令观察需重测。")
            else:
                print("请再次手动唤醒验证设备在线。无响应时该段测试作废。")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("port")
    p.add_argument("output", type=Path)
    modes = p.add_mutually_exclusive_group()
    modes.add_argument("--continuous", action="store_true", help="单次唤醒连续五词及超时检查")
    modes.add_argument("--series", action="store_true", help="每轮唤醒一次，随机说五条口令")
    modes.add_argument("--noise-only", action="store_true", help="仅补测非指令观察及在线确认")
    modes.add_argument("--wake-once", action="store_true", help="每轮只说一次唤醒词，不重试")
    p.add_argument("--rounds", type=int, default=10)
    p.add_argument("--noise-seconds", type=int, default=300)
    args = p.parse_args()
    if args.noise_only and args.noise_seconds <= 0:
        p.error("单独观察时长需大于零。")
    if args.rounds < 1 or args.noise_seconds < 0 or args.output.exists():
        p.error("轮数需为正，时长不能为负，输出文件不能已存在。")
    import serial  # Available in the experiment computer's IDF environment.
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with serial.Serial(args.port, 115200, timeout=0.2) as device:
        run(device, args.output, args.rounds, args.noise_seconds, args.continuous, args.series,
            args.noise_only, args.wake_once)
