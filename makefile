BUILD_PATH =$(CURDIR)/build

tdso:
	@"$(MAKE)" -C target/tdso BUILD_DIR=$(BUILD_PATH)/tdso ROOT_PATH=$(CURDIR)

program:
	@"$(MAKE)" -C target/tdso BUILD_DIR=$(BUILD_PATH)/tdso ROOT_PATH=$(CURDIR) flash

clean:
	@rm -rf $(BUILD_PATH)
	@$(MAKE) -C tests clean

test:
	@$(MAKE) -C tests run

.PHONY: tdso program clean test
