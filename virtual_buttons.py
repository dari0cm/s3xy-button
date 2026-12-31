"""USB pairing and gesture controls for the XIAO firmware."""

import time
import tkinter as tk
from tkinter import ttk

import serial
from serial.tools import list_ports


GESTURES = ("Single press", "Double press", "Long press")
BUTTON_COUNT = 4
STATES = {
    "unpaired": "Unpaired",
    "pairing": "Ready to pair",
    "connecting": "Connecting",
    "reconnecting": "Reconnecting",
    "ready": "Connected",
}


class BenchApp:
    def __init__(self, root):
        self.root = root
        self.port = None
        self.buffer = bytearray()
        self.verified = False
        self.deadline = 0.0
        self.next_status = 0.0
        self.rows = []
        self.message = tk.StringVar(value="Select the XIAO’s USB serial port.")
        self.selection = tk.StringVar()

        root.title("S3XY Button Bench")
        root.minsize(630, 290)
        main = ttk.Frame(root, padding=20)
        main.pack(fill="both", expand=True)
        toolbar = ttk.Frame(main)
        toolbar.pack(fill="x", pady=(0, 16))
        ttk.Label(toolbar, text="USB port").pack(side="left", padx=(0, 8))
        self.ports = ttk.Combobox(
            toolbar, textvariable=self.selection, state="readonly", width=16
        )
        self.ports.pack(side="left")
        ttk.Button(toolbar, text="Refresh", command=self.refresh_ports).pack(
            side="left", padx=8
        )
        self.connect_button = ttk.Button(
            toolbar, text="Connect", command=self.toggle_connection
        )
        self.connect_button.pack(side="left")

        buttons = ttk.Frame(main)
        buttons.pack(fill="x")
        buttons.columnconfigure(1, weight=1)
        for slot in range(1, BUTTON_COUNT + 1):
            ttk.Label(buttons, text=f"Button {slot}").grid(
                row=slot, column=0, sticky="w", padx=(0, 12), pady=5
            )
            state = tk.StringVar(value="—")
            ttk.Label(buttons, textvariable=state, width=15).grid(
                row=slot, column=1, sticky="w"
            )
            pair = ttk.Button(
                buttons, text="Pair", command=lambda n=slot: self.send(f"PAIR {n}")
            )
            pair.grid(row=slot, column=2, padx=4)
            presses = []
            for gesture, label in enumerate(GESTURES, start=1):
                button = ttk.Button(
                    buttons, text=label,
                    command=lambda n=slot, g=gesture: self.send(f"PRESS {n} {g}"),
                )
                button.grid(row=slot, column=gesture + 2, padx=4)
                presses.append(button)
            self.rows.append((state, pair, presses))
            self.set_state(slot, None)

        ttk.Separator(main).pack(fill="x", pady=(16, 10))
        ttk.Label(main, textvariable=self.message, wraplength=585).pack(anchor="w")
        self.refresh_ports()
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.after(40, self.poll)

    def set_state(self, slot, state):
        label, pair, presses = self.rows[slot - 1]
        label.set(STATES.get(state, "—"))
        pair.configure(state="normal" if state == "unpaired" else "disabled")
        for button in presses:
            button.configure(state="normal" if state == "ready" else "disabled")

    def refresh_ports(self):
        devices = sorted(
            list_ports.comports(),
            key=lambda port: (port.vid not in (0x2886, 0x2FE3), port.device),
        )
        ports = [port.device for port in devices]
        self.ports.configure(values=ports)
        if self.selection.get() not in ports:
            self.selection.set(ports[0] if ports else "")

    def toggle_connection(self):
        if self.port:
            self.disconnect("Disconnected.")
            return
        selected = self.selection.get()
        if not selected:
            self.message.set("Plug in the XIAO, then click Refresh.")
            return
        try:
            self.port = serial.Serial(selected, 115200, timeout=0, write_timeout=0.25)
            self.port.reset_input_buffer()
        except (serial.SerialException, OSError) as exc:
            self.disconnect(str(exc))
            return
        self.deadline = time.monotonic() + 4
        self.next_status = time.monotonic()
        self.connect_button.configure(text="Disconnect")
        self.ports.configure(state="disabled")
        self.message.set(f"Checking {selected} for S3XY bench firmware…")

    def disconnect(self, message):
        if self.port:
            self.port.close()
        self.port = None
        self.verified = False
        self.buffer.clear()
        for slot in range(1, BUTTON_COUNT + 1):
            self.set_state(slot, None)
        self.connect_button.configure(text="Connect")
        self.ports.configure(state="readonly")
        self.message.set(message)

    def send(self, command):
        if self.port:
            try:
                self.port.write(f"{command}\n".encode("ascii"))
            except (serial.SerialException, OSError) as exc:
                self.disconnect(str(exc))

    def handle_line(self, line):
        fields = line.split()
        if line == "S3XY BENCH 1" and not self.verified:
            self.verified = True
            self.next_status = 0.0
            self.message.set("Select Pair beside an unpaired button.")
        elif self.verified and len(fields) == 3 and fields[0] == "STATE":
            slot, state = fields[1:]
            if slot in ("1", "2", "3", "4") and state in STATES:
                self.set_state(int(slot), state)
        elif self.verified and len(fields) == 3 and fields[:2] == ["OK", "PAIR"]:
            self.message.set(f"Button {fields[2]} is advertising. Open Add S3XY Button in the Commander now.")
        elif self.verified and len(fields) == 4 and fields[:2] == ["OK", "PRESS"]:
            if fields[3] in ("1", "2", "3"):
                gesture = GESTURES[int(fields[3]) - 1]
                self.message.set(f"Button {fields[2]} · {gesture} queued for BLE.")
        elif self.verified and line.startswith("ERR "):
            self.message.set(line[4:])

    def poll(self):
        if self.port:
            try:
                self.buffer.extend(self.port.read(self.port.in_waiting))
                while b"\n" in self.buffer:
                    line, _, self.buffer = self.buffer.partition(b"\n")
                    self.handle_line(line.decode("ascii", errors="replace").strip())
                if len(self.buffer) > 1024:
                    self.buffer.clear()
                now = time.monotonic()
                if not self.verified and now >= self.deadline:
                    self.disconnect("No response from the S3XY bench firmware on this port.")
                elif now >= self.next_status:
                    self.next_status = now + 0.75
                    self.send("STATUS" if self.verified else "HELLO")
            except (serial.SerialException, OSError) as exc:
                self.disconnect(str(exc))
        self.root.after(40, self.poll)

    def close(self):
        if self.port:
            self.port.close()
        self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    BenchApp(window)
    window.mainloop()
