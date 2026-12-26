import contextlib
import io
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from tools import check_bc547 as probe
from tools import prepare_button as button


class WiringProbe(unittest.TestCase):
    def test_sequence_and_restore(self):
        events = []
        with patch.object(probe, "configure", side_effect=lambda _, b: events.append(str(b))), \
                patch.object(probe, "set_bases", side_effect=lambda _, n: events.append(n)), \
                contextlib.redirect_stdout(io.StringIO()):
            probe.measure(-1, lambda _: None)
        self.assertEqual(events, ["True"] + [0, 1, 3, 1] * 3 + [0, "False"])

    def test_interrupt_releases_clock_last(self):
        events = []

        def interrupt(_):
            if events[-1] == probe.BOTH:
                raise KeyboardInterrupt

        with patch.object(probe, "configure", side_effect=lambda _, b: events.append(str(b))), \
                patch.object(probe, "set_bases", side_effect=lambda _, n: events.append(n)), \
                contextlib.redirect_stdout(io.StringIO()), self.assertRaises(KeyboardInterrupt):
            probe.measure(-1, interrupt)
        self.assertEqual(events[-4:], [3, 1, 0, "False"])


class Button(unittest.TestCase):
    def test_reject_garbage(self):
        for data in [b"", bytes(500), b"not a dtb"]:
            with self.assertRaises(ValueError):
                button.patch(data)

    @unittest.skipUnless(shutil.which("dtc"), "optional device-tree-compiler missing")
    def test_only_button_changes(self):
        tree = b"""
        /dts-v1/;
        / {
            model = "HMUF02 4G Modem Stick";
            serial-number = "SAMPLE";
            soc@0 {
                serial@78af000 { status = "disabled"; };
                tlmm: pinctrl@1000000 {
                    gpio-controller;
                    #gpio-cells = <2>;
                    other-state { bias-pull-down; };
                    keypins: button-default-state {
                        pins = "gpio37";
                        function = "gpio";
                        bias-pull-up;
                    };
                };
            };
            gpio-keys {
                pinctrl-0 = <&keypins>;
                button-restart {
                    linux,code = <408>;
                    gpios = <&tlmm 37 1>;
                };
            };
        };
        """
        original = subprocess.check_output(["dtc", "-q", "-I", "dts", "-O", "dtb"], input=tree)
        candidate = button.patch(original)
        self.assertEqual(len(candidate), len(original))
        props = button.parse(candidate)[1]
        self.assertEqual(props[("/", "serial-number")][0], b"SAMPLE\0")
        self.assertIn((button.BUTTON, "bias-pull-down"), props)
        self.assertEqual(props[(button.KEY, "gpios")][0][4:], struct.pack(">II", 37, 0))
        for invalid in (candidate, original[:-1], original.replace(b"HMUF02", b"BADREV"),
                        original.replace(b"gpio37", b"gpio38"), original.replace(b"disabled", b"enabled!")):
            with self.assertRaises(ValueError):
                button.patch(invalid)
        with tempfile.TemporaryDirectory() as root:
            src = Path(root) / "source.dtb"
            out = Path(root) / "candidate.dtb"
            src.write_bytes(original)
            button.prepare(src, out)
            self.assertEqual(src.read_bytes(), original)
            self.assertEqual(out.read_bytes(), candidate)
            with self.assertRaises(FileExistsError):
                button.prepare(src, out)


class Guards(unittest.TestCase):
    def test_setup_requires_explicit_flag(self):
        for args in [[], ["install"], ["install", "--meter"], ["install", "--bc547", "extra"]]:
            res = subprocess.run(["sh", "tools/setup.sh", *args], capture_output=True)
            self.assertEqual(res.returncode, 64)

    @unittest.skipIf(Path("/sys/firmware/devicetree/base/model").exists(), "not a host PC")
    def test_non_board_preflight(self):
        proc = subprocess.run(["build/himi-panel", "--check"], capture_output=True)
        self.assertEqual(proc.returncode, 1)
        self.assertIn(b"GPIO untouched", proc.stderr)


if __name__ == "__main__":
    unittest.main()
