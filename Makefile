# compile with HYPRLAND_HEADERS=<path_to_hl> make all
# make sure that the path above is to the root hl repo directory, NOT src/
# and that you have ran `make protocols` in the hl dir.

.PHONY: all debug clean

BUILD_DIR = build

# The .so is copied, then renamed into place: that replaces the file, so a copy
# Hyprland has loaded stays intact. Overwriting it in place would crash Hyprland.
all:
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && cmake -DCMAKE_BUILD_TYPE=Release ..
	cmake --build $(BUILD_DIR)
	cp $(BUILD_DIR)/libhyprland-virtual-desktops.so ./virtual-desktops.so.tmp
	mv -f ./virtual-desktops.so.tmp ./virtual-desktops.so

debug:
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && cmake -DCMAKE_BUILD_TYPE=Debug ..
	cmake --build $(BUILD_DIR)
	cp $(BUILD_DIR)/libhyprland-virtual-desktops.so ./virtual-desktops.so.tmp
	mv -f ./virtual-desktops.so.tmp ./virtual-desktops.so

clean:
	rm -rf $(BUILD_DIR) virtual-desktops.so
