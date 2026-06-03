# Tetris for BoredOS

A classic Tetris, written as a native [Nova](https://github.com/boredos/nova) client.
Implements the standard 7-bag randomizer, SRS rotation with wall kicks, a ghost
piece, hard drop, and a level-based gravity curve.

## Controls

| Key | Action |
|-----|--------|
| Left / Right, `A` / `D` | Move |
| Up, `W` | Rotate |
| Down, `S` | Soft drop |
| Space | Hard drop |
| `R` | Restart |
| `Esc` / `Q` / close | Quit |

## Building

Like the other BoredOS userland repos, this builds against the shared SDK
(`libc` + Nova's `libui` / `libnovaproto` / `libtheme`).

**Integrated** (the BoredOS build passes the SDK in):

```sh
make BOREDOS_SDK=/path/to/shared/sdk
```

**Standalone** — with no SDK, the Makefile bootstraps one. It uses peer
checkouts of `../libc` and `../nova` if present, otherwise clones them:

```sh
make
```

Produces `tetris.elf`. Install into an initrd root with:

```sh
make DESTDIR=/path/to/initrd/root install   # -> $(DESTDIR)/bin/tetris.elf
```

## Integration

To have it fetched and built as part of the OS, add a line to
`tools/fetch_external.sh` in the [BoredOS](https://github.com/BoredOS/BoredOS) repo:

```
tetris|https://github.com/boredos/tetris.git|main
```
