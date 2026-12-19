VirGL for AROS mainline x86_64, test package 0.2.0 revision 10
==============================================================

A test package, not a finished release. For checking how AROS behaves on a
VirtIO-GPU adapter with VirGL inside a QEMU/KVM virtual machine. It does
nothing on real graphics hardware.

What it does
------------
- virtiogfx.hidd drives the desktop on QEMU's VirtIO-GPU adapter.
- OpenGL programs (gl.library, Mesa 26.2.7) render on the host GPU through
  VirGL. No per-program setting is needed: on the VirtIO-GPU screen Mesa
  picks VirGL, on other screens it keeps using the software renderer.

Requirements
------------
Guest: AROS mainline x86_64 (ABIv1), a nightly of 2026-12-01 or later. Built
on master d62cf1f6 (the source of nightly 2026-12-01) and tested on that
nightly. Three system libraries are replaced by builds of that revision, so
a much newer system may not match; revision 10 was also checked on
nightly 2026-12-14. For nightlies from 2026-11-24 to
2026-11-30 use revision 7; for older systems 0.2.0-test5.

Host: QEMU with virglrenderer and an OpenGL display (gtk,gl=on or
sdl,gl=on), a working host OpenGL driver, KVM. The guest needs exactly this
adapter setup:

    -vga none -device virtio-vga-gl,xres=1280,yres=720

Host/run-qemu-linux.sh holds a complete command line. It has not been run
on a Linux host yet; the package was tested with QEMU on macOS (software
CPU emulation).

Files
-----
Libs/gallium.library            replaces the system file
Libs/gl.library                 replaces the system file
Libs/mesa3dgl26-2.library       replaces or adds the file; Install makes it
                                the system's OpenGL (ENVARC:SYS/GL.default)
Devs/Drivers/gallium.hidd       replaces the system file
Devs/Drivers/virgl.hidd         new
Devs/Drivers/virtiogfx.hidd     new
Tools/virglglprobe              test program
Tools/glcheck                   short test with time per frame
Tools/glstress                  loads textures, draws, can end without
                                closing OpenGL
Tools/StressLoop                script: glstress ten times, then a report
Install, Rollback               AROS Shell scripts
grub-entry.txt                  the boot loader line
Host/run-qemu-linux.sh          QEMU command line for a Linux host

Installation
------------
1. Copy this drawer to the AROS disk, open a Shell and CD into it.
2. Execute Install
   The replaced files are first copied to SYS:VirGL-rollback-0.2.0-r10.
   The originals stay there after Rollback, so the package can be installed
   and removed repeatedly. Installing over 0.2.0-test1, test2, test6,
   revision 7, 8 or 9 is fine: Install takes over the system files
   saved by the earlier package.
3. Add the line from grub-entry.txt to boot/grub/grub.cfg. The driver has
   to be loaded by the boot loader; it does not work from Devs/Monitors.
4. Shut down, start QEMU with the VirtIO-GPU adapter, pick the entry with
   the added line.

Checks
------
    Tools/virglglprobe virgl

prints GL_RENDERER (expected to contain "virgl") and PASS or FAIL for clear,
triangle, texture, blend, depth and stencil tests. On a boot without the
VirtIO-GPU adapter "Tools/virglglprobe softpipe" checks the software
renderer the same way.

ENV:VirGL-Status says which renderer the last OpenGL program got:
"virgl", or "softpipe:" followed by the reason VirGL could not be used,
for example "card has no 3D". glcheck prints it too. When VirGL cannot
start, programs get the software renderer instead of no OpenGL at all.
While a program waits more than 3 seconds for the host it says "virgl:
waiting for the host (more than 3 s)", and goes back to "virgl" when the
host has answered.

A program that crashes or quits without closing OpenGL used to leave its
textures and buffers on the host until the guest was restarted. The
driver now releases them within about a second. ENV:VirGL-Released counts
what was released this way (contexts, resources, kilobytes). To try it:

    CD Tools
    Execute StressLoop

It runs a program ten times that ends without closing OpenGL, then
prints VirGL-Released (expected: contexts=10), VirGL-Status and a glcheck
result.

Then start any OpenGL program, for example LibreSprite with
GUI_RENDERER=GPU.

For a slow program, the driver prints the time it spent per kind of work
to the debug output when a program closes OpenGL (the serial log when the
system boots with debug=serial on the GRUB line): lines that begin with
[virgl-stats] (commands, submits, uploads, downloads, frame
readback and copy). Please add them to a report about speed.

The driver also keeps counters that diagnostic programs can read from
the system's telemetry (the "VirGL client counters" object): OpenGL
contexts and host resources that are alive now, commands, submits,
kilobytes uploaded and downloaded, frames presented, waits of more than
3 seconds for the host, commands given up on, late answers, contexts the
host refused, programs that got the software renderer, and what was
released after programs ended. They count from the start of the driver
and are never reset; nothing is written to disk. GPUInfo shows them in
its VirGL section.

When reporting, please send the output of

    GetEnv VirGL-Status
    GetEnv VirGL-Released

after the program you tried, and frames per second if the program shows
them.

Removal
-------
    Execute Rollback

restores the saved files and the previous ENVARC:SYS/GL.default, and
removes the two new drivers. Remove the
virtiogfx.hidd line from grub.cfg as well: an entry that names a missing
module does not boot.

Known issue, please report
--------------------------
On nightly 2026-11-24, in our virtual machine without KVM, running
Tools/StressLoop (ten programs that end without closing OpenGL) was
followed by a Software Failure requester in two runs of two: once in the
file system task, once in the Shell when the script had finished. The
results of the script were complete and the disk had no errors. Programs
that close OpenGL normally (glcheck, virglglprobe) did not show it. If you
see a Software Failure after an OpenGL program, please send the text of
the requester and what was started before it.

Known limits
------------
- Each frame of an OpenGL window is read back from the host and copied to
  the screen by the guest, so OpenGL windows are slower than the host GPU
  allows. Full-screen scan-out without the copy is not done yet.
- The mouse pointer is drawn by the guest.
- One screen resolution, set on the QEMU command line (xres, yres).
- The driver must be the only display adapter (-vga none).
- Release after a program has ended covers what is on the host. The
  memory Mesa itself allocated inside the guest for that program stays
  until reboot.
- A drawing command may take the host up to 120 seconds, other OpenGL
  commands 30 seconds. If the host takes longer, that program keeps
  running without a picture and VirGL-Status says "virgl: stopped, the
  host did not answer"; programs started meanwhile use the software
  renderer, and VirGL works again once the host has answered. A different
  limit can be set for a test with SetEnv VirGL-Timeout <milliseconds>
  (rounded up to whole seconds).

Changes since 0.2.0-test1
-------------------------
- Much faster: commands are sent without a fence. QEMU answers a fenced
  command only when it polls fences, every 10 ms, so every command cost
  about 10 ms. In our test (no KVM): 4 to 9 ms per frame instead of 73 to
  92, and 64 textures load in 0.06 s instead of 2.6 s.
- What a program leaves behind when it ends without closing OpenGL is
  released on the host.
- The driver waits much longer for a slow host (before: one second), says
  so in ENV:VirGL-Status, and recovers when the host answers late.

Changes in 0.2.0 revision 10
----------------------------
Install now sets ENVARC:SYS/GL.default to mesa3dgl26-2, the OpenGL
library of this package, and Rollback restores the previous setting.
Nightlies that ship Mesa 26.3 (mesa3dgl26-3.library, for example
2026-12-14) name their own library there, so with revision 9 OpenGL
programs kept the software renderer and "Tools/virglglprobe virgl" failed
with "unexpected renderer". The program files are those of revision 9.
If revision 9 is installed on such a nightly, Install takes it over and
fixes the setting.

Changes in 0.2.0 revision 9
---------------------------
virgl.hidd 26.10 keeps the counters described under Checks, for
diagnostic programs such as GPUInfo. No other file changed: the
remaining files are those of revision 8, built on the source of nightly
2026-12-01. Install takes over an installed revision 8.

Changes in 0.2.0 revision 8
---------------------------
The same features as revision 7, built on the source of nightly 2026-12-01.
The OpenGL libraries now include what mainline changed since 2026-11-24,
among it new window colour buffers cleared to black. Install takes over an
installed revision 7.

Changes in 0.2.0 revision 7
---------------------------
The same files as 0.2.0-test6. Only the package name changed: builds are
now counted as revisions (r7 follows test6), and Install takes over an
installed test6.

Changes in 0.2.0-test6
----------------------
The same features as 0.2.0-test5, built for nightlies from 2026-11-24.

Changes in 0.2.0-test5
----------------------
- Software renderer instead of no OpenGL when the card offers VirGL but
  it cannot start (for example the host refuses a context), with the
  reason in ENV:VirGL-Status. A card without 3D gives the reason too.
- ENV:VirGL-Timeout sets the wait for the host, as in the ABIv11 package.
- The mainline and ABIv11 packages now share the version number and
  have the same features (ABIv11 test3 and test4 had no mainline
  counterpart).

Source
------
github.com/tomaszstaniak/AROS, branch virgl-mainline-20261213 (commit e3000cd5),
on master d62cf1f6.
Display driver base and gl.library drawable additions by John Knipper;
VirGL client, Mesa glue and tests continue github.com/tomaszstaniak/aros-virgl.
AROS parts are under the AROS Public License, Mesa under its own licences
(see the mainline tree).
