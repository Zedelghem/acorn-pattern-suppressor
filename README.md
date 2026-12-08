# Pattern Suppressor for Acorn

An [Acorn](https://flyingmeat.com/acorn/) plugin that removes regular repeating patterns from an
image: halftone screens from scanned prints, paper and canvas texture, scan lines, and similar.

It is an independent Acorn port of the idea behind
**[Pattern Suppressor for Photoshop](https://ft.rognemedia.no)** by Jonas M. Rogne (Chain),
Ronald Chambers (RONC) and Francesco Pierfederici. If you use Photoshop, use the original. See
[Credits](#credits).

![Acorn's Filter menu showing Pattern Suppressor with its Aggressive and Normal items](docs/acorn-menu.jpg)

<p>
  <img src="docs/acorn-before.jpg" width="49%" alt="Acorn showing the test image with its patterns">
  <img src="docs/acorn-after.jpg" width="49%" alt="Acorn showing the same image after the filter">
</p>

*Before (left) and after **Filter ▸ Pattern Suppressor ▸ Aggressive** (right).
Acorn 8.7.3 with [`docs/test-pattern.png`](docs/test-pattern.png), a synthetic test image you can
try the plugin on.*

## Install

### Download

1. Download the zip from the [latest release](https://github.com/Zedelghem/acorn-pattern-suppressor/releases/latest) and unzip it.
2. In Acorn, choose **Help ▸ Open Acorn's App Support Folder**.
3. Move `Pattern Suppressor.acplugin` into the `Plug-Ins` folder there and restart Acorn.

### Build from source

You need a Mac with Acorn and Apple's command line tools (`xcode-select --install`). The full
Xcode app is not required.

```sh
git clone https://github.com/Zedelghem/acorn-pattern-suppressor.git
cd acorn-pattern-suppressor
sh build.sh
```

`build.sh` compiles `Pattern Suppressor.acplugin` (universal: Apple silicon and Intel), signs it
ad hoc, and copies it to `~/Library/Application Support/Acorn/Plug-Ins/`. Restart Acorn afterwards.

If your copy of Acorn keeps its plugins somewhere else, choose
**Help ▸ Open Acorn's App Support Folder** in Acorn and copy `Pattern Suppressor.acplugin` into the
`Plug-Ins` folder there.

## Use

1. Select a bitmap layer. Duplicate it first if you want to compare before and after.
2. Choose **Filter ▸ Pattern Suppressor ▸ Normal**.
3. If the pattern is still visible, undo and try **Aggressive**.

| Menu item  | What it does |
|------------|--------------|
| Normal     | Suppresses frequencies at least 4× stronger than their surroundings. Right for most images. |
| Aggressive | Lowers that to 2.5×. Removes heavy halftone patterns, at the cost of some fine detail. |

Large layers take a while (on the order of 30 seconds for 24 megapixels) and Acorn does not respond
while the filter runs.

## How it works

A repeating pattern is spread over the whole picture, but in the frequency domain it is a handful
of isolated bright spots. The plugin, for each of the red, green and blue channels:

1. **Pads** the layer to a power-of-two size with a mirrored border that fades out, so the image
   edges do not show up as a pattern of their own.
2. Runs a **2D Fourier transform**.
3. Estimates the smooth **background** of the spectrum (a local average of the log amplitude,
   computed twice so the peaks do not inflate it).
4. **Clamps every peak** that stands out from that background by more than the threshold down to
   the background level. The low frequencies (periods longer than about 33 px) are never touched,
   and the two axes are judged along their own line, because they carry the image's real
   horizontal and vertical edges.
5. Applies a **Nyquist filter**: the top quarter of the frequency range is faded down to 50 %.
6. Runs the **inverse transform** and crops the padding away.

Pixels are processed as 32-bit floats, so 16-bit images keep their precision. Alpha is not changed.

## Differences from the Photoshop original

| | Photoshop original | This plugin |
|---|---|---|
| Workflow | Three actions, with a mask you paint by hand in between | One menu command, fully automatic |
| Protecting the image ("the star") | You paint it back in | Automatic (step 4 above) |
| Modes | Luminosity only, per channel, or 3D | Per channel only |
| Strength | Normal / Aggressive, adjustable with a Curves layer | Normal / Aggressive, fixed |
| Tweaking the spectrum by hand | Yes | No |
| Result | Flattened, RGB, 16 bpc, 300 ppi, on a new layer | Current layer, in place, document unchanged |

This is not a line-by-line port. The original consists of compiled Photoshop filters and a
Photoshop action set, neither of which can run in Acorn. This plugin reimplements the same steps
(padding, automatic suppression, Nyquist filtering) in new code and will not give pixel-identical
results.

## Limitations

- A faint trace of the pattern can remain within a few pixels of the image border.
- Patterns with a period longer than about 33 px are deliberately left alone.
- The Fourier transform is a plain single-threaded radix-2 implementation. It is easy to read and
  has no dependencies, but it is slower than Accelerate/vDSP would be.
- Memory use is about 22 bytes per pixel of the padded size. A layer just over a power of two
  (say 4100 px wide) is padded to the next one (8192 px).
- Only bitmap layers are supported.

## Development

| File | Purpose |
|------|---------|
| `ps_core.h` | The whole algorithm in plain C. It uses nothing from macOS, so it can be compiled and tested on any platform. |
| `PatternSuppressor.m` | The Acorn plugin: menu items, and Core Image ↔ float buffer. |
| `Info.plist` | Bundle metadata. |
| `build.sh` | Build and install. |
| `test.c` | Self-check for `ps_core.h`. |

Run the self-check on any platform with a C compiler:

```sh
cc -O2 test.c -lm -o test && ./test
```

It builds a synthetic image, adds an axis-aligned dot screen and a 30° line screen, and asserts
that the pattern is mostly removed while a pattern-free image is left nearly unchanged. It also
writes `dirty.ppm`, `fixed.ppm` and `clean_processed.ppm` so you can look at the result.

Acorn's plugin interface is described in the
[Acorn plugin documentation](https://flyingmeat.com/acorn/docs-8.0/plugin_documentation.html) and
the [Acorn SDK](https://github.com/ccgus/AcornSDK).

## Credits

All credit for the method goes to the authors of
[Pattern Suppressor for Photoshop](https://ft.rognemedia.no):

- **Jonas M. Rogne (Chain)**: the Pattern Suppressor action set and its documentation.
- **Ronald Chambers (RONC)** and **Francesco Pierfederici**: the Fourier transform plugins,
  building on FFT_RGB by Alex Chirokov and Phil Thornton.
- **Angrux**: Apple silicon builds of the plugins.

Their plugin source code is at [rechmbrs/FtPattern](https://github.com/rechmbrs/FtPattern).

This project is not affiliated with or endorsed by them, by Adobe, or by Flying Meat. It contains
no code or files from the original package and does not use FFTW.

## License

[MIT](LICENSE). The original Pattern Suppressor for Photoshop has its own terms; see its Readme.
