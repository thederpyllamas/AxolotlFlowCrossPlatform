ARCHS = armv7 arm64
TARGET = iphone:clang:10.3:8.0

include $(THEOS)/makefiles/common.mk

APPLICATION_NAME = AxolotlFlow

AxolotlFlow_FILES = \
	src/main.mm \
	src/AxolotlViewController.mm \
	shared_cpp/engine/LevelLoader.cpp \
	shared_cpp/engine/GameSimulation.cpp \
	shared_cpp/gfx/PngLoader.cpp \
	shared_cpp/gfx/SpriteBatch2D.cpp \
	shared_cpp/gfx/AxolotlMeshBuilder.cpp \
	shared_cpp/gfx/Renderer3D.cpp \
	shared_cpp/audio/PcmAudioMixer.cpp \
	shared_cpp/app/AxolotlApp.cpp

AxolotlFlow_FRAMEWORKS = UIKit Foundation OpenGLES QuartzCore AudioToolbox CoreGraphics
AxolotlFlow_CCFLAGS = -std=c++14 -stdlib=libc++ -fno-sized-deallocation -O3 -Wall -Wextra -Ishared_cpp -DAXOLOTL_IOS=1
AxolotlFlow_OBJCCFLAGS = -std=c++14 -stdlib=libc++ -fno-sized-deallocation -O3 -fobjc-arc -Wall -Wextra -Ishared_cpp -DAXOLOTL_IOS=1
AxolotlFlow_LDFLAGS = -lc++abi

include $(THEOS_MAKE_PATH)/application.mk

after-AxolotlFlow-stage::
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/levels
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui
	mkdir -p $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/sfx
	cp -r ../android/app/src/main/assets/levels/* $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/levels/
	cp ../android/app/src/main/assets/ui/ui_atlas.png $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui/
	cp ../android/app/src/main/assets/ui/font_atlas.png $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/ui/
	cp ../android/app/src/main/assets/sfx/*.wav $(THEOS_STAGING_DIR)/Applications/AxolotlFlow.app/sfx/
