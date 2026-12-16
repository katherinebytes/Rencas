# Ren’cas

A Z.A.T.O. player for the Casio fx-CG50. You need your own copy of the game on a computer. The player and converter contain no game artwork, music or dialogue.

[Player](https://github.com/katherinebytes/Rencas/releases/latest/download/Rencas.g3a) · [Converter](https://github.com/katherinebytes/Rencas/releases/latest/download/Rencas-tools.zip) · [Cas](https://cas.k8i.xyz/)

## Install

1. Download both files and unzip the converter. Use Python 3.10 or newer. On Windows you can use `py` in place of `python3`.
2. Open a terminal in the unzipped folder. Replace the example path with your local Z.A.T.O. folder. The converter looks for `game/images.rpa` and `game/scripts.rpa`. Use a trusted copy of the game.

   ```sh
   python3 -m pip install -r requirements.txt
   python3 tools/prepare.py "/path/to/Z.A.T.O."
   ```

3. Copy `Rencas.g3a` and the three files inside `calculator` to the root of the calculator over USB. The files are `RNCIMG.DAT`, `RNCFRM.DAT` and `RNCTIM.DAT`. Leave existing saves alone.
4. Eject the calculator, disconnect and open Rencas.

Conversion runs locally. Keep the generated files for personal use. For another conversion, pass `--out` with a new folder.

## Controls

EXE advances or finishes a line. LEFT goes back. EXIT brings up the menu. F1 saves and F2 loads. OPTN and ALPHA are quick save and quick load. F4 opens history. F5 toggles auto and F6 toggles skip.

The calculator version skips video and sound. Some effects and layouts differ from the original. Tested in emuCasioCalc. Physical hardware is unverified.

## Build the player

With PrizmSDK and Pillow installed, run `make SDK=/path/to/PrizmSDK`. The add-in goes in `DistHW`. The interface uses hand-drawn glyphs and a generated landscape. The headers in `compat` contain lookup tables, file names and timing information used to address the local data files.

After `make`, push `DistHW/Rencas.g3a` with your changes to `main`. GitHub Actions checks the file and publishes it to [Cas](https://cas.k8i.xyz/) through the latest release. Changes to the converter also update the ZIP.

The converter includes [unrpyc](tools/vendor/unrpyc/LICENSE). The player uses [miniz](src/miniz/miniz_tinfl.c). Z.A.T.O. is by FERRY. This is an unofficial port.

*AI-Assisted, Codex, GPT-6, macOS 27.2.1*
