import os, struct, subprocess, sys, tempfile, unittest

SCRIPT = os.path.join(os.path.dirname(__file__), "check_image_size.py")

DEFAULT_SLOT = 0x140000   # default.csv: 1310720 bytes, two OTA slots
MIN_SPIFFS_SLOT = 0x1E0000  # min_spiffs.csv: 1966080 bytes, two OTA slots


def entry(ptype, subtype, offset, size, label):
    return (b"\xaa\x50" + bytes([ptype, subtype])
            + struct.pack("<II", offset, size)
            + label.encode().ljust(16, b"\0") + b"\0" * 4)


def table_bin(app_size):
    """A binary table as PlatformIO writes it: nvs, otadata, two OTA slots."""
    data = (entry(1, 2, 0x9000, 0x5000, "nvs")
            + entry(1, 0, 0xE000, 0x2000, "otadata")
            + entry(0, 0x10, 0x10000, app_size, "app0")
            + entry(0, 0x11, 0x10000 + app_size, app_size, "app1")
            + entry(1, 0x82, 0x10000 + 2 * app_size, 0x20000, "spiffs")
            + b"\xeb\xeb" + b"\xff" * 14 + b"\0" * 16)  # MD5 entry
    return data + b"\xff" * (0xC00 - len(data))


def build(d, image_size, table=None):
    with open(os.path.join(d, "firmware.bin"), "wb") as f:
        f.write(b"\xe9" * image_size)
    if table is not None:
        with open(os.path.join(d, "partitions.bin"), "wb") as f:
            f.write(table)
    return d


def run(*args):
    return subprocess.run([sys.executable, SCRIPT, *map(str, args)],
                          capture_output=True, text=True)


class T(unittest.TestCase):
    def test_too_big_fails_printing_both_sizes(self):
        # #507 "Too big fails": the issue's Standard on 8.0.0, a 1332496-byte
        # firmware.bin in the 1310720-byte default slot.
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, 1332496, table_bin(DEFAULT_SLOT)))
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn("1332496 bytes", r.stdout)
        self.assertIn("1310720 bytes", r.stdout)
        self.assertIn("by 21776 bytes", r.stdout)
        self.assertTrue(r.stdout.startswith("FAIL:"), r.stdout)

    def test_fits_passes_printing_share_used(self):
        # #507 "Fits passes": the share of the slot used is printed.
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, 983040, table_bin(MIN_SPIFFS_SLOT)))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("ok:", r.stdout)
        self.assertIn("983040 bytes", r.stdout)
        self.assertIn("1966080 bytes", r.stdout)
        self.assertIn("50.0% used", r.stdout)
        self.assertIn("983040 bytes free", r.stdout)

    def test_exactly_full_slot_passes(self):
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, DEFAULT_SLOT, table_bin(DEFAULT_SLOT)))
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("100.0% used, 0 bytes free", r.stdout)

    def test_one_byte_over_fails(self):
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, DEFAULT_SLOT + 1, table_bin(DEFAULT_SLOT)))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("by 1 bytes", r.stdout)

    def test_min_free_fails_when_margin_short(self):
        # #507 "Examples fit": 200,000 bytes free asked of each example.
        with tempfile.TemporaryDirectory() as d:
            b = build(d, MIN_SPIFFS_SLOT - 199999, table_bin(MIN_SPIFFS_SLOT))
            short = run("--min-free", 200000, b)
            enough = run("--min-free", 199999, b)
        self.assertEqual(short.returncode, 1, short.stdout)
        self.assertIn("under the 200000 bytes asked", short.stdout)
        self.assertEqual(enough.returncode, 0, enough.stdout)

    def test_smallest_app_slot_counts(self):
        # An OTA image must fit whichever slot is not running.
        t = (entry(0, 0x00, 0x10000, 0x200000, "factory")
             + entry(0, 0x10, 0x210000, 0x100000, "ota_0"))
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, 0x100001, t))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("(ota_0)", r.stdout)

    def test_firmware_path_and_csv_table(self):
        csv = ("# Name, Type, SubType, Offset, Size, Flags\n"
               "nvs,      data, nvs,     0x9000,  0x5000,\n"
               "otadata,  data, ota,     0xe000,  0x2000,\n"
               "app0,     app,  ota_0,   0x10000, 0x1E0000,\n"
               "app1,     app,  ota_1,   0x1F0000,0x1E0000,\n"
               "spiffs,   data, spiffs,  0x3D0000,128K,\n")
        with tempfile.TemporaryDirectory() as d:
            build(d, 1000)
            p = os.path.join(d, "t.csv")
            with open(p, "w") as f:
                f.write(csv)
            r = run("--partitions", p, os.path.join(d, "firmware.bin"))
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("of 1966080 bytes", r.stdout)

    def test_slot_given_outright(self):
        with tempfile.TemporaryDirectory() as d:
            r = run("--slot", 1000, build(d, 1001))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("1001 bytes", r.stdout)
        self.assertIn("1000 bytes", r.stdout)

    def test_no_table_is_an_error_not_a_pass(self):
        with tempfile.TemporaryDirectory() as d:
            r = run(build(d, 10))
        self.assertEqual(r.returncode, 2, r.stdout)
        self.assertIn("--partitions or --slot", r.stdout)

    def test_missing_image_is_an_error(self):
        with tempfile.TemporaryDirectory() as d:
            r = run(d)
        self.assertEqual(r.returncode, 2, r.stdout)

    def test_any_build_over_fails_the_run(self):
        with tempfile.TemporaryDirectory() as a, \
                tempfile.TemporaryDirectory() as b:
            r = run(build(a, 10, table_bin(DEFAULT_SLOT)),
                    build(b, DEFAULT_SLOT + 5, table_bin(DEFAULT_SLOT)))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertEqual(len(r.stdout.splitlines()), 2, r.stdout)


if __name__ == "__main__":
    unittest.main()
