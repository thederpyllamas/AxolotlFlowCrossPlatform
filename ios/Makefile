IOS_PROFILE ?= legacy

ifeq ($(IOS_PROFILE),modern)
IOS_SDK_VERSION ?= 16.5
IOS_MIN_VERSION ?= 15.0
ARCHS = arm64
TARGET = iphone:clang:$(IOS_SDK_VERSION):$(IOS_MIN_VERSION)
else
IOS_SDK_VERSION ?= 10.3
IOS_MIN_VERSION ?= 8.0
ARCHS = armv7 arm64
TARGET = iphone:clang:$(IOS_SDK_VERSION):$(IOS_MIN_VERSION)
endif

include $(THEOS)/makefiles/common.mk

APPLICATION_NAME = AxolotlFlow

AxolotlFlow_FILES = \
	src/main.mm \
	src/AxolotlViewController.mm \
	shared_cpp/engine/LevelLoader.cpp \
	shared_cpp/engine/GameSimulation.cpp \
	shared_cpp/gfx/PngLoader.cpp \
	shared_cpp/gfx/AxolotlMeshBuilder.cpp \
	shared_cpp/audio/PcmAudioMixer.cpp \
	shared_cpp/app/AxolotlApp.cpp

AxolotlFlow_CCFLAGS = -std=c++14 -stdlib=libc++ -O3 -Wall -Wextra -Ishared_cpp -DAXOLOTL_IOS=1
AxolotlFlow_OBJCCFLAGS = -std=c++14 -stdlib=libc++ -O3 -fobjc-arc -Wall -Wextra -Ishared_cpp -DAXOLOTL_IOS=1
ifeq ($(IOS_PROFILE),modern)
AxolotlFlow_FILES += \
	shared_cpp/gfx/MetalContext.mm \
	shared_cpp/gfx/MetalRenderer3D.mm \
	shared_cpp/gfx/MetalSpriteBatch2D.mm
AxolotlFlow_FRAMEWORKS = UIKit Foundation Metal QuartzCore AudioToolbox AVFoundation CoreGraphics
AxolotlFlow_CCFLAGS += -DAXOLOTL_GFX_METAL=1
AxolotlFlow_OBJCCFLAGS += -DAXOLOTL_GFX_METAL=1
AxolotlFlow_LDFLAGS =
else
AxolotlFlow_FILES += \
	shared_cpp/gfx/SpriteBatch2D.cpp \
	shared_cpp/gfx/Renderer3D.cpp
AxolotlFlow_FRAMEWORKS = UIKit Foundation OpenGLES QuartzCore AudioToolbox AVFoundation CoreGraphics
AxolotlFlow_CCFLAGS += -fno-sized-deallocation
AxolotlFlow_OBJCCFLAGS += -fno-sized-deallocation
AxolotlFlow_LDFLAGS = -lc++abi
endif

include $(THEOS_MAKE_PATH)/application.mk

after-AxolotlFlow-stage::
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/levels
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/sfx
	cp -r ../android/app/src/main/assets/levels/* $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/levels/
	cp ../android/app/src/main/assets/ui/ui_atlas.png $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui/
	cp ../android/app/src/main/assets/ui/font_atlas.png $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui/
	cp ../android/app/src/main/assets/sfx/*.wav $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/sfx/
ifeq ($(IOS_PROFILE),modern)
	python3 -c 'import plistlib; p = "$(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/Info.plist"; f = open(p, "rb"); d = plistlib.load(f); f.close(); d["MinimumOSVersion"] = "$(IOS_MIN_VERSION)"; d["UIRequiredDeviceCapabilities"] = ["arm64", "opengles-2"]; d["UILaunchScreen"] = {}; f = open(p, "wb"); plistlib.dump(d, f); f.close()'
endif
