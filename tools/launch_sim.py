# PlatformIO extra script for [env:yun]: after a plain build, launch the
# desktop simulator. Not run for upload (or any other explicit target).
Import("env")
import os, subprocess
from SCons.Script import COMMAND_LINE_TARGETS

def launch_sim(source, target, env):
    project = env.subst("$PROJECT_DIR")
    # Close any simulator from a previous build so windows don't pile up.
    subprocess.run(["pkill", "-f", ".pio/build/native/program"])
    # Detached, so the build finishes without waiting for the window; the
    # simulator's own build/output goes to a log instead of this terminal.
    log = open(os.path.join(project, ".pio", "launch_sim.log"), "w")
    subprocess.Popen(["bash", os.path.join(project, "tools", "run_sim.sh")],
                     stdout=log, stderr=subprocess.STDOUT, start_new_session=True)

# Plain build only: any explicit target (upload, clean, debug, ...) skips it.
if not COMMAND_LINE_TARGETS:
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", launch_sim)
