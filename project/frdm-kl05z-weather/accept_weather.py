#!/usr/bin/env python3
import argparse
import json
import math
import sys
import time

MAX_LINE_BYTES = 512
FIELDS = (
    ("temperature_centi_c", "temperature", 100, "°C"),
    ("humidity_milli_pct", "humidity", 1000, "%RH"),
    ("pressure_pa", "pressure", 100, "hPa"),
    ("illuminance_lux", "illuminance", 1, "lx"),
)


class AcceptanceError(Exception):
    pass


def finite_number(text):
    try:
        value = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError("必须是有限数值") from None
    if not math.isfinite(value):
        raise argparse.ArgumentTypeError("必须是有限数值")
    return value


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description="通过 OpenSDA（115200 8N1）验收气象节点")
    parser.add_argument("--port", required=True, help="串口设备，例如 /dev/cu.usbmodemXXXX 或 COM3")
    parser.add_argument("--samples", type=int, default=6, help="连续有效样本数，至少 2（默认：6）")
    parser.add_argument("--period", type=finite_number, default=2.0, help="预期周期，秒（默认：2）")
    parser.add_argument("--tolerance", type=finite_number, help="周期允许的绝对误差，秒（默认：周期的 15%%）")
    parser.add_argument("--timeout", type=finite_number, help="等待首帧/下一帧的超时，秒（默认：至少 5 秒）")
    parser.add_argument("--temperature", nargs=2, metavar=("MIN", "MAX"), type=finite_number,
                        default=(0, 50), help="温度 °C（默认：0 至 50）")
    parser.add_argument("--humidity", nargs=2, metavar=("MIN", "MAX"), type=finite_number,
                        default=(10, 95), help="相对湿度 %%RH（默认：10 至 95）")
    parser.add_argument("--pressure", nargs=2, metavar=("MIN", "MAX"), type=finite_number,
                        default=(800, 1100), help="现场气压 hPa（默认：800 至 1100）")
    parser.add_argument("--illuminance", nargs=2, metavar=("MIN", "MAX"), type=finite_number,
                        default=(0, 54613), help="BH1750 照度 lx（默认：0 至 54613；饱和读数不通过）")
    args = parser.parse_args(argv)
    if args.samples < 2 or args.period <= 0:
        parser.error("--samples 必须至少为 2，--period 必须大于 0")
    if args.tolerance is None:
        args.tolerance = args.period * 0.15
    if not 0 <= args.tolerance < args.period:
        parser.error("--tolerance 必须大于等于 0 且小于 --period")
    max_interval = args.period + args.tolerance
    if not math.isfinite(max_interval):
        parser.error("--period 和 --tolerance 的和必须是有限值")
    if args.timeout is None:
        args.timeout = max(5.0, max_interval + 1.0)
    if args.timeout <= max_interval:
        parser.error("--timeout 必须大于 --period + --tolerance")
    for _, name, _, _ in FIELDS:
        low, high = getattr(args, name)
        if low > high:
            parser.error(f"--{name} 的 MIN 不能大于 MAX")
    if args.illuminance[0] < 0:
        parser.error("--illuminance 的 MIN 不能为负")
    return args


def read_frame(port, deadline):
    line = bytearray()
    while time.monotonic() < deadline:
        data = port.read(1)
        arrival = time.monotonic()
        if arrival >= deadline:
            break
        if data == b"\n":
            return bytes(line).strip(), arrival
        line.extend(data)
        if len(line) > MAX_LINE_BYTES:
            raise AcceptanceError(f"串口帧超过 {MAX_LINE_BYTES} 字节或缺少换行")
    detail = "（收到不完整的行）" if line else ""
    raise AcceptanceError(f"等待串口数据超时{detail}")


def check_frame(line, args):
    try:
        frame = json.loads(line.decode("ascii"))
    except ValueError:
        raise AcceptanceError(f"不是有效的 ASCII JSON：{line!r}") from None
    if not isinstance(frame, dict):
        raise AcceptanceError("JSON 帧必须是对象")
    if frame.get("status") == "error":
        raise AcceptanceError(f"固件报告错误：{frame.get('reason', '未说明原因')!r}")
    if frame.get("status") != "ok":
        raise AcceptanceError(f"无效的 status：{frame.get('status')!r}")

    values = []
    for key, name, scale, unit in FIELDS:
        raw = frame.get(key)
        if type(raw) is not int:
            raise AcceptanceError(f"{key} 缺失或不是整数")
        if name == "illuminance" and frame.get("illuminance_saturated") is True:
            raise AcceptanceError("BH1750 照度读数已饱和")
        low, high = getattr(args, name)
        try:
            value = raw / scale
        except OverflowError:
            raise AcceptanceError(f"{key} 的数值超出可表示范围") from None
        if not low <= value <= high:
            raise AcceptanceError(f"{key} 换算为 {value:g} {unit}，超出 [{low:g}, {high:g}] {unit}")
        values.append(value)
    return values


def accept(port, args):
    port.reset_input_buffer()
    deadline = time.monotonic() + args.timeout
    line, arrival = read_frame(port, deadline)
    if not line.startswith(b"{"):
        # Clearing the USB buffer can cut a frame in half.
        line, arrival = read_frame(port, deadline)

    intervals = []
    for number in range(1, args.samples + 1):
        try:
            temp, humidity, pressure, illuminance = check_frame(line, args)
        except AcceptanceError as exc:
            raise AcceptanceError(f"第 {number} 帧：{exc}") from None
        gap_label = "首帧" if not intervals else f"间隔 {intervals[-1]:.3f} s"
        print(f"[{number}/{args.samples}] {temp:.2f} °C | {humidity:.3f} %RH | "
              f"{pressure:.2f} hPa | {illuminance:.0f} lx | {gap_label}", flush=True)
        if number == args.samples:
            break
        previous = arrival
        line, arrival = read_frame(port, previous + args.timeout)
        interval = arrival - previous
        if abs(interval - args.period) > args.tolerance:
            raise AcceptanceError(f"第 {number}→{number + 1} 帧间隔 {interval:.3f} s，"
                                  f"预期 {args.period:g} ± {args.tolerance:g} s")
        intervals.append(interval)

    print(f"PASS：{args.samples} 帧均在范围内，已检查 {len(intervals)} 个采样间隔；"
          f"最短 {min(intervals):.3f} s，平均 {sum(intervals) / len(intervals):.3f} s，"
          f"最长 {max(intervals):.3f} s。")


def main(argv=None):
    args = parse_args(argv)
    try:
        import serial
        if not hasattr(serial, "Serial"):
            raise ImportError
    except ImportError:
        print("缺少 pyserial，请运行：python3 -m pip install pyserial", file=sys.stderr)
        return 2

    try:
        with serial.Serial(args.port, 115200, bytesize=serial.EIGHTBITS,
                           parity=serial.PARITY_NONE, stopbits=serial.STOPBITS_ONE,
                           timeout=0.1, xonxoff=False, rtscts=False, dsrdtr=False) as port:
            print(f"验收 {args.port}：115200 8N1，等待 {args.samples} 帧，"
                  f"目标周期 {args.period:g} ± {args.tolerance:g} s。", flush=True)
            accept(port, args)
    except AcceptanceError as exc:
        print(f"FAIL：{exc}", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"串口错误：{exc}；确认设备名，并关闭占用串口的终端。", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("已中止验收。", file=sys.stderr)
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main())
