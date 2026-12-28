# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Installs the library, then builds a program with only what was installed.
#   install_check.py <cmake> <build folder> <C compiler> <program.c> <work folder>
import shutil, subprocess, sys

cmake, build, cc, program, work = sys.argv[1:]
shutil.rmtree(work, ignore_errors=True)
subprocess.run([cmake, "--install", build, "--prefix", work], check=True, stdout=subprocess.DEVNULL)
subprocess.run([cc, "-I" + work + "/include", program, "-L" + work + "/lib", "-lbid", "-lm", "-o", work + "/program"], check=True)
sys.exit(subprocess.run([work + "/program"]).returncode)
