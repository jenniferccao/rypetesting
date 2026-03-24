#!/usr/bin/env python3
"""
Soil Moisture Sensor Reader
----------------------------
Reads analog moisture readings from an Arduino over USB serial,
prints raw + averaged values with timestamps.

Usage:  python3 soil_moisture_reader.py
"""

import time
import serial  # pip install pyserial
from collections import deque
from datetime import datetime

# ── Configuration ────────────────────────────────────────────────
SERIAL_PORT = "/dev/ttyACM0"   # Change to match your setup (e.g. /dev/ttyUSB0)
BAUD_RATE   = 9600
WINDOW_SIZE = 5                # Number of readings for the moving average
RETRY_DELAY = 3                # Seconds to wait before reconnecting
# ─────────────────────────────────────────────────────────────────


def open_serial(port: str, baud: int) -> serial.Serial:
    """Open and return a serial connection."""
    ser = serial.Serial(port, baud, timeout=1)
    time.sleep(2)  # Allow Arduino to reset after serial connect
    print(f"[INFO] Connected to {port} at {baud} baud")
    return ser


def parse_reading(raw_line: str) -> int | None:
    """
    Parse a single line from the Arduino.
    Returns the integer reading, or None if the line is malformed.
    """
    stripped = raw_line.strip()
    if not stripped:
        return None
    try:
        return int(stripped)
    except ValueError:
        # Skip any non-integer data (headers, debug text, etc.)
        return None


def moving_average(window: deque) -> float:
    """Compute the mean of the values currently in the window."""
    return sum(window) / len(window)


def format_output(raw: int, avg: float) -> str:
    """Build the display string with a timestamp."""
    ts = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    return f"[{ts}]  Moisture: {raw}  |  Avg({WINDOW_SIZE}): {avg:.1f}"


def read_loop(ser: serial.Serial) -> None:
    """
    Continuously read lines from the serial port, compute a
    moving average, and print formatted output.
    """
    window: deque[int] = deque(maxlen=WINDOW_SIZE)

    while True:
        raw_line = ser.readline().decode("utf-8", errors="replace")
        value = parse_reading(raw_line)

        if value is None:
            continue  # Skip blank / malformed lines

        window.append(value)
        avg = moving_average(window)
        print(format_output(value, avg))


def main() -> None:
    """Entry point: connect, read, and auto-retry on failure."""
    print("Soil Moisture Reader — press Ctrl+C to quit\n")

    while True:
        try:
            ser = open_serial(SERIAL_PORT, BAUD_RATE)
            read_loop(ser)

        except serial.SerialException as e:
            # Handles disconnects and port-not-found errors
            print(f"[ERROR] Serial error: {e}")
            print(f"[INFO]  Retrying in {RETRY_DELAY}s...")
            time.sleep(RETRY_DELAY)

        except KeyboardInterrupt:
            print("\n[INFO] Stopped by user.")
            break

        finally:
            # Clean up if the port was opened
            try:
                ser.close()
            except Exception:
                pass


if __name__ == "__main__":
    main()
