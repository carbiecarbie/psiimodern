# The Linux build

```sh
./packaging/build-linux.sh
```

This writes `dist/PSIIModern-x86_64.AppImage`. It needs podman or docker and a network connection. The toolchain, SDL 2.32.10 and Nuked-OPN2 are fetched into a container and `~/.cache/psiimodern-build`, outside the checkout. The AppImage needs glibc 2.35 or later.

```sh
chmod +x PSIIModern-x86_64.AppImage
./PSIIModern-x86_64.AppImage
```

- Saves and settings are in `~/.local/share/PSIIModern/shared`, or under `$XDG_DATA_HOME`.
- The ROM is chosen with `zenity` or `kdialog`. Without either, or with `PSII_BUILTIN_PICKER=1`, the player shows its own file list, which a controller can use.
- The Brazilian Portuguese translation from Japanese is inside the AppImage and is found automatically.
- Questions and errors use SDL's message boxes, which need a mouse, touch or keyboard.
