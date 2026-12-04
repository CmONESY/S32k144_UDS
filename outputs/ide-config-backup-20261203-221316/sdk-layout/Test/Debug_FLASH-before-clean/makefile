################################################################################
# Automatically-generated file. Do not edit!
################################################################################

-include ../makefile.init

RM := rm -rf

# All of the sources participating in the build are defined here
-include sources.mk
-include src/subdir.mk
-include board/subdir.mk
-include SDK/rtos/osif/subdir.mk
-include SDK/platform/drivers/src/pins/subdir.mk
-include SDK/platform/drivers/src/lpuart/subdir.mk
-include SDK/platform/drivers/src/lpit/subdir.mk
-include SDK/platform/drivers/src/lpi2c/subdir.mk
-include SDK/platform/drivers/src/lin/subdir.mk
-include SDK/platform/drivers/src/interrupt/subdir.mk
-include SDK/platform/drivers/src/ftm/subdir.mk
-include SDK/platform/drivers/src/flexcan/subdir.mk
-include SDK/platform/drivers/src/edma/subdir.mk
-include SDK/platform/drivers/src/clock/S32K1xx/subdir.mk
-include SDK/platform/devices/S32K144/startup/subdir.mk
-include SDK/platform/devices/subdir.mk
-include SDK/S32K144_SDK_4.0.1/rtos/osif/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/pins/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/lpuart/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/lpit/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/lpi2c/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/lin/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/interrupt/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/ftm/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/flexcan/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/edma/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/drivers/src/clock/S32K1xx/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/devices/S32K144/startup/subdir.mk
-include SDK/S32K144_SDK_4.0.1/platform/devices/subdir.mk
-include Project_Settings/Startup_Code/subdir.mk
-include subdir.mk
-include objects.mk

ifneq ($(MAKECMDGOALS),clean)
ifneq ($(strip $(C_DEPS)),)
-include $(C_DEPS)
endif
endif

-include ../makefile.defs

# Add inputs and outputs from these tool invocations to the build variables 
SECONDARY_SIZE += \
Test.siz \


# All Target
all: Test.elf secondary-outputs

# Tool invocations
Test.elf: $(OBJS) C:/Users/Administrator/workspaceS32DS.3.5/Test/Project_Settings/Linker_Files/S32K144_64_flash.ld $(USER_OBJS)
	@echo 'Building target: $@'
	@echo 'Invoking: Standard S32DS C Linker'
	arm-none-eabi-gcc -o "Test.elf" "@Test.args"  $(USER_OBJS) $(LIBS)
	@echo 'Finished building target: $@'
	@echo ' '

Test.siz: Test.elf
	@echo 'Invoking: Standard S32DS Print Size'
	arm-none-eabi-size --format=berkeley Test.elf
	@echo 'Finished building: $@'
	@echo ' '

# Other Targets
clean:
	-$(RM) ./*
	-@echo ' '

secondary-outputs: $(SECONDARY_SIZE)

.PHONY: all clean dependents

-include ../makefile.targets
