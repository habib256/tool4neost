# tool4neost

Native tools for the Atari ST, STE and Mega ST, tested in the
[NeoST](https://github.com/habib256/neost) emulator.

| Tool | What it does |
| --- | --- |
| [TOS File Cmd](tosFileCommander) | Two-panel GEMDOS file manager: verified copies, disk images and archives opened as folders, floppy tools, text editor, picture viewers, YM and SNDH music. Full screen or in a GEM window. [Manual](tosFileCommander/docs/MANUAL.md) |

![TOS File Cmd's two panels in medium resolution](tosFileCommander/docs/screenshots/01-panels.png)

## Download

[TOS File Cmd 0.4.0](https://github.com/habib256/tool4neost/releases/tag/tosfilecmd-0.4.0): bootable 720 KB and 360 KB floppy images, and both
programs for a hard disk.

## Build

You need `m68k-elf-gcc` (`brew install m68k-elf-gcc`) and Python 3.

```sh
make          # the programs, in tosFileCommander/build/
make disk     # the bootable floppies, in tosFileCommander/dist/
make test     # host tests, no emulator needed
make bench    # drives the real program in NeoST
```

`make bench` expects a built NeoST next to this repository
(`../neost/build/neost-headless`). Set `NEOST` to use another one; see
[the bench guide](tosFileCommander/bench/README.md).

In NeoST, mount a copy of `tosFileCommander/dist/TOSFC-0.4.0.st` as drive A:
and reset. TOS File Cmd starts from the `AUTO` folder.

## Origin

TOS File Cmd was imported with its full history from
[habib256/tosfilecmd](https://github.com/habib256/tosfilecmd) at revision
[dc077b9](https://github.com/habib256/tosfilecmd/tree/dc077b950111ef87709fc4084a0115a7840c6797).
In this repository, `git log dc077b9` lists the original commits.

By Arnaud Verhille. Free software under the [GNU GPL v3](LICENSE), with
[third-party credits](tosFileCommander/THIRD-PARTY.md).
