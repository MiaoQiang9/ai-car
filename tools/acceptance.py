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


def run(port, output, rounds, noise_seconds, continuous=False):
    input("确认板端已断网、未接车。回车后按一次板上的 RESET，等待 SPEECH_READY。")
    port.reset_input_buffer()
    limit = time.monotonic() + 30
    while time.monotonic() < limit:
        line = port.readline().decode("utf-8", "replace").strip()
        if line == "SPEECH_READY":
            break
        if "HALT " in line:
            raise RuntimeError("设备初始化失败，请检查配置。")
    else:
        raise RuntimeError("30 秒内未看到 SPEECH_READY。")
    plan = list(WORDS) * rounds
    random.shuffle(plan)
    stats = {k: Counter() for k in WORDS}
    with output.open("x", newline="", encoding="utf-8-sig") as f:
        writer = csv.writer(f)
        writer.writerow(["trial", "expected", "events", "result"])
        if continuous:
            events, result = continuous_trial(port)
            writer.writerow([1, "WAKE 1 3 4 2 5 TIMEOUT", " ".join(map(str, events)), result])
            print(result, events)
            return
        for index, expected in enumerate(plan, 1):
            print(f"[{index}/{len(plan)}]", end=" ")
            events = trial(port, expected)
            result = classify(expected, events)
            stats[expected][result] += 1
            writer.writerow([index, CODES[expected], " ".join(map(str, events)), result])
            f.flush()
            print(result, events)
        for k, counts in stats.items():
            print(WORDS[k], dict(counts))
        if noise_seconds:
            input(f"回车开始 {noise_seconds} 秒静音和非指令对话测试，不说唤醒词。")
            limit = time.monotonic() + noise_seconds
            noise = Counter()
            while time.monotonic() < limit:
                e = read_event(port)
                if e is not None:
                    noise[e] += 1
            writer.writerow(["noise", noise_seconds, str(dict(noise)), "observed"])
            print("非指令事件", dict(noise))
            print("请再次手动唤醒验证设备在线。无响应时该段测试作废。")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("port")
    p.add_argument("output", type=Path)
    p.add_argument("--continuous", action="store_true", help="单次唤醒连续五词及超时检查")
    p.add_argument("--rounds", type=int, default=10)
    p.add_argument("--noise-seconds", type=int, default=300)
    args = p.parse_args()
    if args.rounds < 1 or args.noise_seconds < 0 or args.output.exists():
        p.error("轮数需为正，时长不能为负，输出文件不能已存在。")
    import serial  # Available in the experiment computer's IDF environment.
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with serial.Serial(args.port, 115200, timeout=0.2) as device:
        run(device, args.output, args.rounds, args.noise_seconds, args.continuous)
