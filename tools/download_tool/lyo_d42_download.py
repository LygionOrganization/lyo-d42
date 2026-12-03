"""Windows portable downloader. No flash operation starts without explicit input."""
from pathlib import Path
import argparse
import json
import os
import queue
import subprocess
import sys
import threading
import time
import tempfile
from flasher_core import verify_package, flash_arguments


def package_root():
    if getattr(sys, "frozen", False):
        return Path(sys._MEIPASS) / "payload"
    return Path(__file__).resolve().parent


def cli():
    parser = argparse.ArgumentParser()
    parser.add_argument("--package", type=Path, default=package_root())
    parser.add_argument("--self-test", action="store_true", help="Verify runtime without accessing hardware")
    parser.add_argument("--verify", action="store_true", help="Read-only package verification")
    parser.add_argument("--report", type=Path, help="Write verification results as JSON")
    parser.add_argument("--flash", action="store_true", help="Explicitly program the selected serial port")
    parser.add_argument("--log", type=Path, help="Flash log path")
    parser.add_argument("--port")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--erase", action="store_true", help="Erase all flash before programming")
    args = parser.parse_args()
    if args.verify or args.self_test:
        result = {}
        try:
            m = verify_package(args.package)
            if args.self_test:
                import esptool
                import serial
                import tkinter as tk
                from serial.tools import list_ports
                window=tk.Tk();window.withdraw();window.update_idletasks();window.destroy()
                stubs=list((Path(esptool.__file__).parent/"targets/stub_flasher").rglob("esp32s3.json"))
                if not stubs:raise RuntimeError("ESP32-S3 flash stub is missing")
                for stub in stubs:json.loads(stub.read_text(encoding="utf-8"))
            result = dict(ok=True, product=m["product"], version=m["version"], files=len(m["files"]), hardware_accessed=False)
        except Exception as exc:
            result = dict(ok=False, error=str(exc), hardware_accessed=False)
        if args.report:
            args.report.write_text(json.dumps(result, indent=2), encoding="utf-8")
        if sys.stdout:
            print(json.dumps(result))
        return 0 if result["ok"] else 1
    if args.flash:
        if args.log:
            sys.stdout=sys.stderr=args.log.open("w",encoding="utf-8",buffering=1)
        import esptool
        esptool.main(flash_arguments(args.package, args.port, args.baud, args.erase))
        return 0
    if args.port or args.erase or args.report or args.log:
        parser.error("Use --verify or --flash explicitly")
    gui(args.package)
    return 0


def gui(root_path):
    import tkinter as tk
    from tkinter import ttk, messagebox
    from serial.tools import list_ports
    root = tk.Tk()
    root.title("Lyo-D42 Firmware Download Tool")
    root.geometry("800x640")
    root.minsize(700, 560)
    lang = tk.StringVar(value="zh")
    port = tk.StringVar()
    baud = tk.StringVar(value="115200")
    erase = tk.BooleanVar(value=False)
    events = queue.Queue()
    running = False
    verified = False
    child = None
    words = {
        "title": ("Lyo-D42 固件下载工具", "Lyo-D42 Firmware Download Tool"),
        "intro": ("ESP32-S3 · 8 MB Flash · 配置使用 boot.mission", "ESP32-S3 · 8 MB Flash · Settings in boot.mission"),
        "port": ("设备端口", "Device port"), "refresh": ("刷新端口", "Refresh ports"),
        "baud": ("波特率", "Baud rate"), "verify": ("校验工具包", "Verify package"),
        "erase": ("恢复出厂状态：烧录前擦除全部 Flash（删除所有配置和任务）", "Factory reset: erase ALL flash before flashing (delete settings and missions)"),
        "start": ("开始烧录", "Start flashing"),
        "hint": ("默认保留配置。请先断开动力电源。无法连接时：按住 BOOT，按一下 RESET，再松开 BOOT。", "Settings are preserved by default. Disconnect motor power. If connection fails: hold BOOT, press RESET, then release BOOT."),
        "idle": ("等待校验工具包；不会自动连接或烧录。", "Waiting for package verification; no automatic connection or flashing."),
        "verified": ("校验通过。请选择实际设备端口，再点击开始烧录。", "Package verified. Select the actual port and click Start flashing."),
        "working": ("正在烧录，请勿拔线或关闭工具。", "Flashing. Do not disconnect or close the tool."),
        "done": ("烧录成功。若未自动启动，请按 RESET。", "Flashing completed. Press RESET if the board does not start."),
        "failed": ("操作失败，详情见日志。", "Operation failed. See the log."),
        "confirm": ("确认清除所有 Flash 数据并烧录？此操作会删除配置和任务。", "Erase all flash and program firmware? This deletes settings and missions."),
        "busy": ("烧录过程中不能关闭工具。请等待完成。", "Wait until flashing completes before closing the tool."),
        "missing": ("请选择设备端口。", "Select a device port."),
    }
    def text(key): return words[key][0 if lang.get() == "zh" else 1]
    frame = ttk.Frame(root, padding=20); frame.pack(fill="both", expand=True)
    heading = ttk.Label(frame, font=("Segoe UI", 19, "bold")); heading.pack(anchor="w")
    intro = ttk.Label(frame); intro.pack(anchor="w", pady=(5, 16))
    language = ttk.Combobox(frame, values=("中文", "English"), state="readonly", width=12)
    language.set("中文"); language.pack(anchor="e")
    fields = ttk.Frame(frame); fields.pack(fill="x", pady=12)
    port_label = ttk.Label(fields); port_label.grid(row=0, column=0, sticky="w")
    ports = ttk.Combobox(fields, textvariable=port, width=24, state="readonly"); ports.grid(row=0, column=1, padx=8)
    refresh = ttk.Button(fields); refresh.grid(row=0, column=2)
    baud_label = ttk.Label(fields); baud_label.grid(row=1, column=0, sticky="w", pady=12)
    speeds = ttk.Combobox(fields, textvariable=baud, values=(115200,460800,921600), state="readonly", width=24)
    speeds.grid(row=1, column=1, padx=8)
    reset = ttk.Checkbutton(frame, variable=erase); reset.pack(anchor="w", pady=8)
    hint = ttk.Label(frame, wraplength=740); hint.pack(fill="x", pady=10)
    buttons = ttk.Frame(frame); buttons.pack(fill="x", pady=8)
    verify_button = ttk.Button(buttons); verify_button.pack(side="left")
    start = ttk.Button(buttons, state="disabled"); start.pack(side="right")
    status_key = "idle"
    status = ttk.Label(frame, wraplength=740); status.pack(fill="x", pady=8)
    log = tk.Text(frame, height=14, wrap="word", state="disabled", font=("Consolas",10)); log.pack(fill="both", expand=True)
    labels = {heading:"title",intro:"intro",port_label:"port",refresh:"refresh",baud_label:"baud",reset:"erase",hint:"hint",verify_button:"verify",start:"start"}
    def render(*_):
        lang.set("zh" if language.get()=="中文" else "en")
        for widget,key in labels.items():widget.configure(text=text(key))
        status.configure(text=text(status_key))
    def append(line):
        log.configure(state="normal");log.insert("end",line);log.see("end");log.configure(state="disabled")
    def set_busy(value):
        nonlocal running
        running=value
        for widget in (refresh,verify_button,reset):widget.configure(state="disabled" if value else "normal")
        for widget in (ports,speeds):widget.configure(state="disabled" if value else "readonly")
        start.configure(state="normal" if verified and not value else "disabled")
    def enumerate_ports():
        old=port.get();ports["values"]=sorted(p.device for p in list_ports.comports())
        if old not in ports["values"]:port.set("")
    def verify():
        nonlocal verified
        if running:return
        verified=False;set_busy(True)
        def work():
            try:events.put(("verified",verify_package(root_path)))
            except Exception as exc:events.put(("error",str(exc)))
        threading.Thread(target=work,daemon=True).start()
    def flash():
        nonlocal status_key
        if running or not verified:return
        if not port.get():messagebox.showerror(text("title"),text("missing"));return
        if erase.get() and not messagebox.askyesno(text("title"),text("confirm")):return
        selected_port,selected_baud,selected_erase=port.get(),int(baud.get()),erase.get()
        set_busy(True);status_key="working";render()
        def work():
            nonlocal child
            try:
                if getattr(sys,"frozen",False):command=[sys.executable]
                else:command=[sys.executable,str(Path(__file__).resolve())]
                command += ["--package",str(root_path),"--flash","--port",selected_port,"--baud",str(selected_baud)]
                if selected_erase:command.append("--erase")
                handle,log_path=tempfile.mkstemp(prefix="Lyo-D42-",suffix=".log");os.close(handle)
                command += ["--log",log_path]
                child=subprocess.Popen(command,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                    creationflags=subprocess.CREATE_NO_WINDOW if os.name=="nt" else 0,
                    env={**os.environ,"PYTHONIOENCODING":"utf-8","PYTHONUNBUFFERED":"1"})
                with open(log_path,"r",encoding="utf-8",errors="replace") as output:
                    while True:
                        chunk=output.read()
                        if chunk:events.put(("log",chunk))
                        if child.poll() is not None:
                            chunk=output.read()
                            if chunk:events.put(("log",chunk))
                            break
                        time.sleep(0.1)
                events.put(("log","\nLog: "+log_path+"\n"))
                code=child.wait();child=None;events.put(("done",code))
            except Exception as exc:events.put(("error",str(exc)))
        threading.Thread(target=work,daemon=True).start()
    def drain():
        nonlocal verified,status_key
        while True:
            try:kind,value=events.get_nowait()
            except queue.Empty:break
            if kind=="log":append(value);continue
            if kind=="verified":verified=True;status_key="verified";append(f"Lyo-D42 {value['version']} — SHA256 OK\n")
            elif kind=="done":status_key="done" if value==0 else "failed"
            else:verified=False;status_key="failed";append(value+"\n")
            set_busy(False);render()
        root.after(100,drain)
    def close():
        if running:messagebox.showinfo(text("title"),text("busy"))
        else:root.destroy()
    refresh.configure(command=enumerate_ports);verify_button.configure(command=verify);start.configure(command=flash)
    language.bind("<<ComboboxSelected>>",render);root.protocol("WM_DELETE_WINDOW",close)
    render();enumerate_ports();verify();drain();root.mainloop()


if __name__ == "__main__":
    try:
        raise SystemExit(cli())
    except Exception as exc:
        if sys.stderr:print(str(exc),file=sys.stderr)
        raise SystemExit(1)
