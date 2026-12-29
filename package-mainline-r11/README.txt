VirGL for AROS mainline x86_64, test package 0.2.0 revision 11
==============================================================

A test package, not a finished release. OpenGL on the host's graphics card for
AROS running in a QEMU virtual machine with a VirtIO-GPU adapter. It does
nothing on real graphics hardware.

What is new
-----------
- For nightlies with Mesa 26.3. OpenGL programs now get Mesa 26.3.0 on VirGL
  too, and EGL programs (OpenGL ES 2) work in windows and pbuffers.
- Only the two drivers are installed. The OpenGL and gallium libraries of the
  system stay as they are.
- On a machine without VirGL (plain VGA, VirtIO-GPU without 3D) programs use
  the system's software renderer. With revision 10 they crashed on nightlies
  with Mesa 26.3.
- Install checks the system first and writes nothing on a system the package
  was not tested with.

Requirements
------------
Guest: AROS mainline x86_64 (ABIv1), nightly 2026-12-26, not the SMP build.
The driver exchanges Mesa's internal structures with the OpenGL library, and
these change without notice, so Install accepts only the OpenGL modules this
revision was tested with. "Setup CHECK" tells whether your system fits and
changes nothing.

Host: QEMU with virglrenderer and an OpenGL display (gtk,gl=on or sdl,gl=on)
and a working host OpenGL driver. The guest needs exactly this adapter setup:

    -vga none -device virtio-vga-gl,xres=1280,yres=720

Host/run-qemu-linux.sh holds a complete command line. It has not been run on a
Linux host yet; the package was tested with QEMU on macOS (software CPU
emulation).

Installation
------------
1. Copy this drawer to the AROS disk, open a Shell and CD into it.
2. Execute Install
   Replaced files are kept in SYS:VirGL-rollback-0.2.0-r11.
3. Add the line from grub-entry.txt to boot/grub/grub.cfg, if it is not there
   from an earlier revision. The boot loader has to load the driver; it does
   not work from Devs/Monitors.
4. Shut down, start QEMU with the VirtIO-GPU adapter and pick that entry.

Over revision 8, 9 or 10: just run Install. It puts the system's own OpenGL
files back, removes the Mesa 26.2 library of the old package and sets
ENVARC:SYS/GL.default to mesa3dgl26-3. For an older revision run the Rollback
of that package first.

Before a system update run Rollback, or update and keep in mind that programs
get the software renderer when the new nightly has another OpenGL library
version; ENV:VirGL-Status then says so.

Checks
------
    Tools/virglglprobe virgl

prints GL_RENDERER (expected to contain "virgl") and PASS or FAIL for each
drawing test. "Tools/virglglprobe softpipe" checks the software renderer on a
machine without VirGL. Tools/glcheck shows the time per frame.

    GetEnv VirGL-Status

says which renderer the last OpenGL program got: "virgl", or "softpipe:" and
the reason, for example "card has no 3D".

Removal
-------
    Execute Rollback

returns to the state before Install. After an upgrade that is the older
revision; its own Rollback then restores the plain system. Files that were
changed after the installation are not touched: Rollback then names them,
changes nothing and keeps the saved files in SYS:VirGL-rollback-0.2.0-r11.

Remove the virtiogfx.hidd line from grub.cfg when no VirGL package is left: an
entry that names a missing file does not boot.

Known issue
-----------
A program that ends without closing OpenGL may be followed by a Software
Failure requester. Seen on nightly 2026-11-24 with an earlier revision. Please
send the text of the requester and what was started before it.

Known limits
------------
- Each frame of an OpenGL window is read back from the host and copied to the
  screen by the guest.
- The mouse pointer is drawn by the guest.
- One screen resolution, set on the QEMU command line (xres, yres).
- The driver must be the only display adapter (-vga none).
- If the host takes longer than 120 seconds for a drawing command or 30 seconds
  for another one, that program keeps running without a picture.
  SetEnv VirGL-Timeout <milliseconds> sets another limit.

Source
------
Built on AROS master a40bd45b7 with the VirGL patches of
github.com/tomaszstaniak/aros-virgl.
Display driver base by John Knipper. AROS parts are under the AROS Public
License, Mesa under its own licences (see the mainline tree).
