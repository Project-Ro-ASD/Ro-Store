#!/usr/bin/python3
import os
import json
import pathlib
import signal
import sys
import time

args = sys.argv[1:]
state = pathlib.Path(os.environ["RO_STORE_TEST_STATE"])
remote_state = pathlib.Path(os.environ["RO_STORE_TEST_REMOTE_STATE"])
remote_values = json.loads(remote_state.read_text()) if remote_state.exists() else {}
mode = os.environ.get("RO_STORE_TEST_MODE", "normal")
command = args[0] if args and args[0] in ("remote-info", "info") else (args[1] if len(args) > 1 else "")
scope = args[0] if args else ""
if command == "remotes":
    if scope == "--user":
        # Gerçek flatpak boş son sütunda sondaki sekmeyi yazmaz.
        trim = (lambda text: text.rstrip("\t")) if mode == "remotes-no-trailing-tab" else (lambda text: text)
        print(trim("flathub\thttps://dl.flathub.org/repo/\t" + ("disabled" if remote_values.get("flathub") is False else "")))
        print(trim("disabled-test\thttps://example.invalid/repo/\t" + ("" if remote_values.get("disabled-test") is True else "disabled")))
elif command == "remote-modify":
    name = args[-1]
    enabled = "--enable" in args
    remote_values[name] = enabled
    remote_state.write_text(json.dumps(remote_values))
elif command == "list":
    if mode == "read-fail-after-install" and state.exists():
        print("simulated read failure", file=sys.stderr)
        sys.exit(5)
    if scope == "--user" and state.exists():
        print("app.test.Test\tTest\t1.0\tflathub\tstable\tx86_64\t1 MB")
elif command == "remote-ls":
    if "--app" in args:
        print("app.test.Test\tTest\t1.0\tstable")
elif command in ("remote-info", "info"):
    if mode == "permission-fail":
        print("permission metadata unavailable", file=sys.stderr)
        sys.exit(3)
    if mode == "permission-slow":
        time.sleep(2)
    print("[Context]\nshared=network;\nfilesystems=xdg-download;")
elif command == "install":
    if os.environ.get("RO_STORE_TEST_ARGS_LOG"):
        with open(os.environ["RO_STORE_TEST_ARGS_LOG"], "a") as log:
            log.write(" ".join(args) + "\n")
            log.write("LC_ALL=%s LANGUAGE=%s stdin_tty=%s stdout_tty=%s\n" % (
                os.environ.get("LC_ALL"), os.environ.get("LANGUAGE"), os.isatty(0), os.isatty(1)))
    if mode in ("pty-progress", "pty-turkish", "pty-turkish-always") and os.isatty(0):
        # Gerçek flatpak stdin terminalse soru sorabilir; yönetici stdin'i /dev/null yapmalı.
        print("stdin bir terminal", file=sys.stderr)
        sys.exit(12)
    if mode == "prompt-hang":
        # Çoklu eşleşme sorusu: gerçek flatpak terminalden yanıt bekler.
        sys.stdout.write("Which do you want to use (0 to abort)? [0-2]: ")
        sys.stdout.flush()
        time.sleep(60)
        sys.exit(1)
    if mode == "password-hang":
        sys.stdout.write("Password: ")
        sys.stdout.flush()
        time.sleep(60)
        sys.exit(1)
    if mode == "silent-hang":
        time.sleep(60)
    if mode == "mutation-fail":
        print("simulated network failure", file=sys.stderr)
        sys.exit(9)
    if mode == "disk-full":
        print("No space left on device", file=sys.stderr)
        sys.exit(28)
    if mode == "crash":
        os.kill(os.getpid(), signal.SIGKILL)
    if mode == "slow-install":
        time.sleep(2)
    if mode in ("pty-turkish", "pty-turkish-always") and sys.stdout.isatty():
        # Türkçe yerelde flatpak "Kuruluyor i/N…" yazar. pty-turkish yalnız yerel
        # C DEĞİLSE Türkçe yazar (yönetici LC_ALL=C vermeli); -always her koşulda yazar.
        turkish = mode == "pty-turkish-always" or os.environ.get("LC_ALL") != "C"
        word = "Kuruluyor" if turkish else "Installing"
        print("\x1b[1m        Kimlik    Dal   İşlem Uzak  İndirme\x1b[22m" if turkish else "\x1b[1m        ID    Branch   Op Remote  Download\x1b[22m")
        print(" 1.     org.test.Runtime   1   i  flathub < 90,0\u00a0MB")
        print(" 2.     app.test.Test      s   i  flathub < 10,0\u00a0MB", flush=True)
        sys.stdout.write("\x1b[?25l\x1b[6n")
        for step in (1, 2):
            for percent in (0, 25, 50, 75, 100):
                sys.stdout.write("\r%s %d/2\u2026 \x1b[2m\u2588\x1b[22m   %d%%  1,0\u00a0MB/sn" % (word, step, percent))
                sys.stdout.flush()
                time.sleep(0.15)
            sys.stdout.write("\n")
        sys.stdout.flush()
    elif mode == "pty-progress":
        # Gerçek flatpak gibi: yalnız terminale ilerleme çizer, --noninteractive'de çizmez.
        if "--noninteractive" in args or not sys.stdout.isatty():
            print("Installing runtime/x/1\nInstalling app/y/1", flush=True)
        else:
            print("\x1b[1m        ID    Branch   Op Remote  Download\x1b[22m")
            print(" 1.     org.test.Runtime   1   i  flathub < 90.0\u00a0MB")
            print(" 2.     app.test.Test      s   i  flathub < 10.0\u00a0MB", flush=True)
            sys.stdout.write("\x1b[?25l\x1b[6n")
            for step in (1, 2):
                for percent in (0, 25, 50, 75, 100):
                    sys.stdout.write("\rInstalling %d/2\u2026 \x1b[2m\u2588\x1b[22m   %d%%  1.0\u00a0MB/s\x1b]9;4;1;%d\x1b\\" % (step, percent, percent))
                    sys.stdout.flush()
                    time.sleep(0.15)
                sys.stdout.write("\n")
            sys.stdout.flush()
    state.write_text("installed")
elif command == "uninstall":
    state.unlink(missing_ok=True)
else:
    sys.exit(7)
