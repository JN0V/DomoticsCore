import os, subprocess, sys, tempfile, unittest

SCRIPT = os.path.join(os.path.dirname(__file__), "check_stack_usage.py")


def run(lines, *args):
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "Core.cpp.su"), "w") as f:
            f.write("".join(lines))
        return subprocess.run([sys.executable, SCRIPT, *args, d],
                              capture_output=True, text=True)


SMALL = "DomoticsCore-Core/src/Core.cpp:10:6:begin\t96\tstatic\n"
BIG = ("DomoticsCore-Core/src/Core.cpp:17:39:"
       "void DomoticsCore::logPromotedRecord(DomoticsCore::FlightRecorder&)"
       "\t1168\tstatic\n")
OTHER_BIG = ("DomoticsCore-OTA/include/DomoticsCore/OTAWebUI.h:90:10:"
             "DomoticsCore::OTAWebUI::buildContexts()\t1216\tstatic\n")


def warnings(r):
    return [l for l in r.stdout.splitlines() if l.startswith("warning:")]


class T(unittest.TestCase):
    def test_oversized_frame_warns_naming_it_and_exits_zero(self):
        # #154, "Frame too big": the warning names the function and its size,
        # and the build does not fail.
        r = run([SMALL, OTHER_BIG])
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(warnings(r), [
            "warning: DomoticsCore::OTAWebUI::buildContexts() uses 1216 B of "
            "stack, over the 1024 B limit "
            "(DomoticsCore-OTA/include/DomoticsCore/OTAWebUI.h)"])

    def test_within_limit_no_warning_exits_zero(self):
        # #154, "Within limits": no warning, exit 0.
        r = run([SMALL, "DomoticsCore-OTA/src/x.cpp:1:1:void f()\t1024\tstatic\n"])
        self.assertEqual(r.returncode, 0)
        self.assertEqual(warnings(r), [])
        self.assertNotIn("warning", r.stdout + r.stderr)
        self.assertIn("ok: 2 boot-path frames, none over 1024 B", r.stdout)

    def test_named_exception_not_warned_but_named_with_its_reason(self):
        # #302, "Named exception": logPromotedRecord at 1168 B gets no
        # warning; the result names it with the reason that it returns before
        # components start. Other frames over the limit are still warned.
        r = run([SMALL, BIG, OTHER_BIG])
        self.assertEqual(r.returncode, 0)
        w = warnings(r)
        self.assertEqual(len(w), 1)
        self.assertIn("OTAWebUI::buildContexts() uses 1216 B", w[0])
        named = [l for l in r.stdout.splitlines()
                 if l.startswith("exception:") and "logPromotedRecord" in l]
        self.assertEqual(len(named), 1, r.stdout)
        self.assertIn("uses 1168 B", named[0])
        self.assertIn("returns before components start", named[0])

    def test_bare_exception_name_from_the_issue_sample(self):
        # The issue's sample line: an unscoped name matches the list's entry.
        r = run(["DomoticsCore-Core/src/x.cpp:1:1:logPromotedRecord\t1168\tstatic\n"])
        self.assertEqual(r.returncode, 0)
        self.assertEqual(warnings(r), [])
        self.assertIn("exception: logPromotedRecord uses 1168 B", r.stdout)
        self.assertIn("returns before components start", r.stdout)
        self.assertIn("none over 1024 B but the named exceptions", r.stdout)

    def test_only_the_listed_function_is_spared(self):
        # A name merely ending like the exception, in another scope, is warned.
        r = run(["DomoticsCore-Core/src/x.cpp:1:1:"
                 "void Other::logPromotedRecord()\t1168\tstatic\n"])
        self.assertEqual(len(warnings(r)), 1)
        self.assertNotIn("exception:", r.stdout)

    def test_default_limit_is_a_quarter_of_the_esp8266_stack(self):
        frame = "DomoticsCore-OTA/src/x.cpp:1:1:void f()\t{}\tstatic\n"
        self.assertEqual(warnings(run([frame.format(1024)])), [])
        r = run([frame.format(1025)])
        self.assertEqual(r.returncode, 0)
        self.assertEqual(len(warnings(r)), 1)
        self.assertIn("void f() uses 1025 B", warnings(r)[0])

    def test_limit_argument(self):
        r = run([SMALL, OTHER_BIG], "--limit", "1300")
        self.assertEqual(warnings(r), [])
        r = run([SMALL], "--limit", "50")
        self.assertEqual(r.returncode, 0)
        self.assertIn("begin uses 96 B of stack, over the 50 B limit", warnings(r)[0])

    def test_off_path_frame_ignored(self):
        r = run(["/pkg/framework/x.c:1:1:app_entry_redefinable\t4160\tstatic\n", SMALL])
        self.assertEqual(r.returncode, 0)
        self.assertEqual(warnings(r), [])

    def test_cpp_scoped_name_kept_whole(self):
        r = run(["DomoticsCore-Core/src/Core.cpp:5:6:DomoticsCore::Core::begin()\t2000\tstatic\n"])
        self.assertEqual(r.returncode, 0)
        self.assertIn("DomoticsCore::Core::begin() uses 2000 B", r.stdout)

    def test_no_frames_warns_and_exits_zero(self):
        r = run([])
        self.assertEqual(r.returncode, 0)
        self.assertIn("no stack-usage frame found", warnings(r)[0])


if __name__ == "__main__":
    unittest.main()
