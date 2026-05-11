# RISC OS Port Report

## Overview

- Project: `Explosion`
- Type: command-only port
- Source root: `.`
- Output tree: `RISCOS`

## Name And Type

- Inferred name: `Explosion` (explicit --name override, confidence: high)
- Project mode: command-only port

## Sources And Entry Points

- Source files: 0
- None

- Entry point sources: 1
  - `src/explosion.c` -> command source (contains main())

## Headers And Makefiles

- Exported headers:
  - None

- Compile-time headers:
  - None

- Generated command makefiles:
  - MakefileExplosion,fe1

## Build Commands

- Run these commands from the source root to build the component:
  - cd RISCOS && riscos-amu export
  - cd RISCOS && riscos-amu -f MakefileExplosion,fe1
  - cd RISCOS && riscos-amu -f MakefileExplosion,fe1 BUILD64=1

## RISC OS Notes

The original desktop program uses SDL3. SDL3 is not available in this RISC OS
build environment, so `src/explosion.c` contains a `__riscos` backend that
implements the small SDL surface used by the demo with native RISC OS SWIs:

- `OS_ScreenMode` selects a 256-colour screen mode.
- `ColourTrans_SetGCOL` selects particle colours.
- `OS_Plot` draws the filled particle rectangles.
- `OS_ReadMonotonicTime` provides the animation timer.

The executable supports `--test` on RISC OS for automated validation without
entering the graphical plotting loop.

## External Libraries

- None discovered by the current heuristics

## Portability Warnings

- The shared source has been adjusted to avoid C99-style for-loop declarations
  so the Norcroft compiler can build it.
- No remaining RISC OS build blockers are known.

## Confidence Notes

- Project name: high confidence from explicit --name override.
- Source discovery: autodiscovered source directory.
- Entry points: high confidence because the scanner only classifies sources that contain main().
- Dependencies: medium confidence because they are inferred from headers and link flags.
- Portability warnings: high confidence because they come from direct pattern matches in the source.
- Command makefiles: high confidence because they were generated from each discovered command source.
