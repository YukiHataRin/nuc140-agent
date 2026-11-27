# 通用 Makefile：專案名稱 = 資料夾名稱；src/*.c 自動加入編譯
# BSP 位置在遠端主機，用 make BSP=... 可覆寫
TARGET  := app
BSP     ?= $(HOME)/nuc140/NUC100BSP
DEV     := $(BSP)/Library/Device/Nuvoton/NUC100Series
STD     := $(BSP)/Library/StdDriver
CC      := arm-none-eabi-gcc
CFLAGS  := -mcpu=cortex-m0 -mthumb -Os -g -Wall -ffunction-sections -fdata-sections \
           -I$(BSP)/Library/CMSIS/Include -I$(DEV)/Include -I$(STD)/inc
LDFLAGS := -mcpu=cortex-m0 -mthumb -T$(DEV)/Source/GCC/gcc_arm.ld -Wl,--gc-sections \
           --specs=nano.specs --specs=nosys.specs -Wl,-Map=build/$(TARGET).map
BSP_SRC := $(DEV)/Source/system_NUC100Series.c $(DEV)/Source/GCC/startup_NUC100Series.S \
           $(addprefix $(STD)/src/,gpio.c sys.c clk.c uart.c retarget.c spi.c)
SRCS    := $(wildcard src/*.c) $(BSP_SRC)
OBJS    := $(patsubst %,build/%.o,$(notdir $(SRCS)))

all: build/$(TARGET).elf build/$(TARGET).bin
	arm-none-eabi-size build/$(TARGET).elf

vpath %.c src $(DEV)/Source $(STD)/src
vpath %.S $(DEV)/Source/GCC
build/%.c.o: %.c ; @mkdir -p build; $(CC) $(CFLAGS) -c $< -o $@
build/%.S.o: %.S ; @mkdir -p build; $(CC) $(CFLAGS) -c $< -o $@
build/$(TARGET).elf: $(OBJS) ; $(CC) $(OBJS) $(LDFLAGS) -o $@ 2>&1 | grep -v "not implemented\|garbage collection\|in function \`_" || true
build/$(TARGET).bin: build/$(TARGET).elf ; arm-none-eabi-objcopy -O binary $< $@

# 先全片抹除再寫入：OpenOCD 的 program 只抹除需要的扇區，在這顆晶片上扇區 0 常抹除不完全導致驗證失敗
flash: build/$(TARGET).elf
	openocd -f interface/nulink.cfg -f target/numicro.cfg \
	  -c "init; halt; flash erase_sector 0 0 last; flash write_image build/$(TARGET).elf" \
	  -c "if {[catch {verify_image build/$(TARGET).elf} r]} {echo \"VERIFY FAILED: $$r\"; shutdown error}; echo \"VERIFY OK: $$r\"; reset run; shutdown"
clean: ; rm -rf build
.PHONY: all flash clean
