import os, subprocess, sys, tempfile, unittest

SCRIPT = os.path.join(os.path.dirname(__file__), "check_stack_usage.py")


def run(lines, *args):
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "Core.cpp.su"), "w") as f:
            f.write("".join(lines))
        return subprocess.run([sys.executable, SCRIPT, *args, d],
                              capture_output=True, text=True)


SMALL = "DomoticsCore-Core/src/Core.cpp:10:6:begin\t96\tstatic\n"
BIG = "DomoticsCore-Core/src/Core.cpp:17:39:logPromotedRecord\t1168\tstatic\n"
OTHER_BIG = ("DomoticsCore-OTA/include/DomoticsCore/OTAWebUI.h:90:10:"
             "DomoticsCore::OTAWebUI::buildContexts()\t1216\tstatic\n")


class T(unittest.TestCase):
    def test_oversized_frame_fails_and_names_function(self):
        r = run([SMALL, OTHER_BIG], "--limit", "1000")
        self.assertEqual(r.returncode, 1)
        self.assertIn("OTAWebUI::buildContexts", r.stdout)

    def test_named_exception_passes_with_its_reason(self):
        # #302: logPromotedRecord stays at 1168 B, over 1024 B, as a named
        # exception whose reason says it returns before components start.
        r = run([SMALL, BIG], "--limit", "1024")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("logPromotedRecord", r.stdout)
        self.assertIn("returns before components start", r.stdout)

    def test_named_exception_matches_gcc_cpp_signature(self):
        # GCC writes a C++ function's .su field as its signature, with return
        # type, namespace and parameters (g++ -fstack-usage on Core.cpp's form).
        for field in (
            "void DomoticsCore::logPromotedRecord(DomoticsCore::FlightRecorder&)",
            "void DomoticsCore::logPromotedRecord(FlightRecorder&)",
            "DomoticsCore::logPromotedRecord(DomoticsCore::FlightRecorder&)",
        ):
            r = run([SMALL, f"DomoticsCore-Core/src/Core.cpp:18:39:{field}\t1168\tstatic\n"],
                    "--limit", "1024")
            self.assertEqual(r.returncode, 0, field + ": " + r.stdout + r.stderr)
            self.assertIn("returns before components start", r.stdout)

    def test_exception_is_not_matched_by_another_scope(self):
        r = run(["DomoticsCore-Core/src/X.cpp:1:1:"
                 "void DomoticsCore::Other::logPromotedRecord(int)\t1168\tstatic\n"],
                "--limit", "1024")
        self.assertEqual(r.returncode, 1)

    def test_exception_does_not_hide_other_frames(self):
        r = run([SMALL, BIG, OTHER_BIG], "--limit", "1024")
        self.assertEqual(r.returncode, 1)
        self.assertIn("error: DomoticsCore::OTAWebUI::buildContexts", r.stdout)

    def test_default_limit_is_a_quarter_of_the_esp8266_stack(self):
        # #302: 1024 B, without --limit.
        frame = "DomoticsCore-OTA/src/x.cpp:1:1:void f()\t{}\tstatic\n"
        self.assertEqual(run([frame.format(1024)]).returncode, 0)
        self.assertEqual(run([frame.format(1025)]).returncode, 1)

    def test_within_limit_passes(self):
        self.assertEqual(run([SMALL, BIG], "--limit", "1200").returncode, 0)

    def test_off_path_frame_ignored(self):
        r = run(["/pkg/framework/x.c:1:1:app_entry_redefinable\t4160\tstatic\n", SMALL])
        self.assertEqual(r.returncode, 0)

    def test_cpp_scoped_name_kept_whole(self):
        r = run(["DomoticsCore-Core/src/Core.cpp:5:6:DomoticsCore::Core::begin()\t2000\tstatic\n"],
                "--limit", "1000")
        self.assertEqual(r.returncode, 1)
        self.assertIn("DomoticsCore::Core::begin()", r.stdout)

    def test_no_frames_fails(self):
        self.assertEqual(run([]).returncode, 1)


if __name__ == "__main__":
    unittest.main()
