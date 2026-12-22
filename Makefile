# macOS developer build. Windows continues to use build.cmd.
SHELL := /bin/sh
# Command Line Tools 27.0 lacks the SwiftUIMacros plugin used by SDK 27.
ifndef MACOS_SDK
MACOS_SDK := macosx
ifeq ($(shell xcrun --sdk macosx --show-sdk-version),27.0)
ifneq ($(findstring /CommandLineTools/,$(shell xcrun --find swiftc)),)
ifneq ($(shell xcrun --sdk macosx26.5 --show-sdk-path 2>/dev/null),)
MACOS_SDK := macosx26.5
endif
endif
endif
endif
OUT := build/macos
APP := $(OUT)/SoftDownload.app
MAC := src/macos
CORE := src/core
export MACOSX_DEPLOYMENT_TARGET := 13.0
TARGET := $(shell uname -m)-apple-macosx$(MACOSX_DEPLOYMENT_TARGET)
CXXFLAGS := -target $(TARGET) -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -MMD -MP
SWIFTFLAGS := -target $(TARGET) -swift-version 5 -parse-as-library -import-objc-header $(MAC)/Bridge.h -lc++ -framework Foundation -framework Security
CORE_OBJECTS := $(addprefix $(OUT)/,catalog.o links.o transfer.o)
MAC_OBJECTS := $(addprefix $(OUT)/,Network.o Bridge.o)
OBJECTS := $(CORE_OBJECTS) $(MAC_OBJECTS)
SOURCES := $(MAC)/Library.swift $(MAC)/Controller.swift $(MAC)/SoftDownload.swift

.PHONY: macos run test-macos
macos: $(APP)/Contents/MacOS/SoftDownload

# Keep the rules disjoint even on case-insensitive volumes (Network.mm vs network.cpp).
$(CORE_OBJECTS): $(OUT)/%.o: $(CORE)/%.cpp Makefile
	mkdir -p $(OUT)
	xcrun --sdk $(MACOS_SDK) clang++ $(CXXFLAGS) -c $< -o $@

$(MAC_OBJECTS): $(OUT)/%.o: $(MAC)/%.mm Makefile
	mkdir -p $(OUT)
	xcrun --sdk $(MACOS_SDK) clang++ $(CXXFLAGS) -fobjc-arc -fblocks -c $< -o $@

$(APP)/Contents/MacOS/SoftDownload: $(OBJECTS) $(SOURCES) $(MAC)/Info.plist LICENSE docs/third-party.txt
	mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Resources
	cp $(MAC)/Info.plist $(APP)/Contents/Info.plist
	cp LICENSE docs/third-party.txt $(APP)/Contents/Resources/
	xcrun --sdk $(MACOS_SDK) swiftc $(SWIFTFLAGS) -O -module-name SoftDownload $(SOURCES) $(OBJECTS) -framework AppKit -framework SwiftUI -o $@
	codesign --force --sign - $(APP)

run: macos
	open $(APP)

$(OUT)/VerifyMac: $(OBJECTS) $(MAC)/Library.swift tests/VerifyMac.swift
	xcrun --sdk $(MACOS_SDK) swiftc $(SWIFTFLAGS) $(MAC)/Library.swift tests/VerifyMac.swift $(OBJECTS) -o $@

test-macos: macos $(OUT)/VerifyMac
	python3 -B tests/run.py

-include $(OBJECTS:.o=.d)
