all:
	C:/devkitPro/devkitARM/bin/arm-none-eabi-gcc -mthumb -mthumb-interwork -O2 -Wall -fomit-frame-pointer -ffast-math -o gameblast_advance.elf main.c -specs=gba.specs
	C:/devkitPro/devkitARM/bin/arm-none-eabi-objcopy -O binary gameblast_advance.elf gameblast_advance.gba
	rm -f gameblast_advance.elf
