# README.md
## GameBlast Advance
A Block Blast! demake for the Game Boy Advance (GBA) written in C.
## How to Use## 1. Build & Run (Windows)

   1. Install [devkitPro / devkitARM](https://devkitpro.org/) to $$C:\devkitPro\devkitARM$$ .
   2. (Optional) Install [mGBA](https://mgba.io/) (or any GBA emulator) to run the ROM.
   3. Double-click $$build.bat$$ .
   * Compiles $$main.c$$ into $$gameblast_advance.gba$$ .
      * Patches the ROM header with $$gbafix.exe$$ so it boots on real GBA hardware and flashcarts.
      * Automatically opens $$gameblast_advance.gba$$ in mGBA (or your default $$.gba$$ emulator) if detected.
      
Manual CLI Build:

arm-none-eabi-gcc -mthumb -mthumb-interwork -O2 -Wall -fomit-frame-pointer -ffast-math -o gameblast_advance.elf main.c -specs=gba.specs
arm-none-eabi-objcopy -O binary gameblast_advance.elf gameblast_advance.gba
gbafix gameblast_advance.gba -t"GAMEBLAST" -c"GBLA" -m"00" -r0

## 2. Controls## Main Menu

* Up / Down: Switch between $$PLAY GAME$$ and $$CUSTOM BLOCK$$ 
* A / Start: Confirm

## Gameplay

* D-Pad: Move the active piece across the 8×8 grid
* A: Place piece on the board
* L / R / Select: Cycle through the 3 pieces in the side tray
* B / Start: Pause ($$RESUME$$ , $$RESTART$$ , $$MENU$$ )

## Custom Block Editor ($$CUSTOM BLOCK$$ )

* D-Pad: Move cursor on the 5×5 grid
* A: Toggle cell on/off
* B: Clear all cells (leaves custom piece disabled if saved empty)
* Start: Save to SRAM and return to Main Menu

## How It Works
## Game Rules & Scoring

* 8×8 Grid & 3-Piece Tray: Each round deals 3 polyominoes from a pool of 21 standard shapes (plus 1 user-drawn shape if enabled). All 3 pieces must be placed before a new set is dealt.
* Line Clears: Filling any complete row or column clears it simultaneously.
* 3-Move Combo Window: Clearing at least one line increments the combo counter ($$X2$$ , $$X3$$ , ...) and resets a 3-move grace timer (shown as 3 dots beside the combo badge on the top HUD). Placing 3 pieces in a row without clearing a line resets the combo to $$0$$ .
* All-Clear ($$UNBELIEVABLE!$$ ): Clearing every remaining block off the 8×8 board awards +300 bonus points.
* Game Over: Triggers immediately when none of the remaining pieces in the tray can fit anywhere on the board.

## Technical Architecture

* Smart Piece Generation ($$refill_tray$$ ): Before dealing a new 3-piece tray, the engine scans all valid placements on the current 8×8 board. Slot 0 is guaranteed to pick a piece that fits, and when free board space drops below 28 cells, the generator prioritizes shapes that immediately complete a row/column while suppressing large 3×3 and 1×5/5×1 blocks.
* Mode 3 Dirty-Rectangle + DMA3 Renderer ($$render_frame$$ ): Runs in GBA Video Mode 3 ($$240×160$$ , 16-bit RGB555) without full-screen redraws. Dirty flags ($$dirty_hud$$ , $$dirty_full_board$$ , $$dirty_cursor$$ , $$dirty_tray$$ , $$dirty_overlay$$ ) ensure only modified tiles are redrawn using 16-bit/32-bit DMA3 transfers during VBlank.
* 8-Bit PSG Audio ($$update_sfx$$ ): Drives GBA Sound Channel 1 (square wave with hardware length and frame-timed gating) for movement, placement, and ascending major-chord clear fanfares, paired with Channel 4 (noise) for line-clear sparkles and game-over effects.
* SRAM Persistence ($$0x0E000000$$ ): Reads and writes raw bytes to battery-backed SRAM using a 4-byte signature ($$GBA1$$ ) to persist the $$BEST$$ high score and the 5×5 custom block bitmask across reboots.

## Files

* $$main.c$$ — Game loop, smart piece generator, Mode 3 renderer, PSG sound driver, custom block editor, and SRAM save/load logic.
* $$gba.h$$ — GBA memory-mapped I/O register addresses, key masks, $$RGB8$$ color macro, and 3×5 bitmap digit font.
* $$build.bat$$ — Windows batch script to compile, fix the ROM header, and launch the emulator.


