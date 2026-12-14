#import "AxolotlViewController.h"

#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#if defined(AXOLOTL_GFX_METAL)
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include "gfx/MetalContext.hpp"
#else
#import <OpenGLES/ES2/gl.h>
#import <OpenGLES/ES2/glext.h>
#endif

#include "app/AxolotlApp.hpp"
#include "app/PlatformBridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

class IosPlatformBridge : public axolotl::PlatformBridge {
public:
    bool readAsset(const std::string& relativePath, std::vector<uint8_t>& outBytes) override {
        outBytes.clear();
        @autoreleasepool {
            NSString* resRoot = [[NSBundle mainBundle] resourcePath];
            if (!resRoot) return false;
            NSString* rel = [NSString stringWithUTF8String:relativePath.c_str()];
            if (!rel) return false;
            NSString* fullPath = [resRoot stringByAppendingPathComponent:rel];
            NSData* data = [NSData dataWithContentsOfFile:fullPath];
            if (!data || data.length == 0) return false;
            const uint8_t* ptr = static_cast<const uint8_t*>(data.bytes);
            outBytes.assign(ptr, ptr + data.length);
            return true;
        }
    }

    std::string getPrefString(const std::string& key, const std::string& defVal) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            id obj = [[NSUserDefaults standardUserDefaults] objectForKey:nsKey];
            if (!obj || ![obj isKindOfClass:[NSString class]]) return defVal;
            const char* utf8 = [static_cast<NSString*>(obj) UTF8String];
            return utf8 ? std::string(utf8) : defVal;
        }
    }

    void setPrefString(const std::string& key, const std::string& val) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            NSString* nsVal = [NSString stringWithUTF8String:val.c_str()];
            [[NSUserDefaults standardUserDefaults] setObject:nsVal forKey:nsKey];
        }
    }

    int getPrefInt(const std::string& key, int defVal) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            id obj = [[NSUserDefaults standardUserDefaults] objectForKey:nsKey];
            if (!obj) return defVal;
            return static_cast<int>([[NSUserDefaults standardUserDefaults] integerForKey:nsKey]);
        }
    }

    void setPrefInt(const std::string& key, int val) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            [[NSUserDefaults standardUserDefaults] setInteger:static_cast<NSInteger>(val) forKey:nsKey];
        }
    }

    bool getPrefBool(const std::string& key, bool defVal) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            id obj = [[NSUserDefaults standardUserDefaults] objectForKey:nsKey];
            if (!obj) return defVal;
            return [[NSUserDefaults standardUserDefaults] boolForKey:nsKey] ? true : false;
        }
    }

    void setPrefBool(const std::string& key, bool val) override {
        @autoreleasepool {
            NSString* nsKey = [NSString stringWithUTF8String:key.c_str()];
            [[NSUserDefaults standardUserDefaults] setBool:(val ? YES : NO) forKey:nsKey];
        }
    }

    void triggerHapticTick() override {
        // Keep silent to avoid legacy system vibration buzz.
    }

    float getDisplayRefreshHz() override {
        return 60.0f;
    }

    void logInfo(const std::string& msg) override {
        NSLog(@"[AxolotlFlow] %s", msg.c_str());
    }

    std::function<bool(const std::string&, const std::string&)> onExportSave;
    std::function<bool()> onImportSave;

    bool requestSaveExport(const std::string& suggestedFilename, const std::string& jsonPayload) override {
        if (onExportSave) return onExportSave(suggestedFilename, jsonPayload);
        return false;
    }

    bool requestSaveImport() override {
        if (onImportSave) return onImportSave();
        return false;
    }
};

}  // namespace

@interface AxolotlRenderView : UIView
@end

@implementation AxolotlRenderView
+ (Class)layerClass {
#if defined(AXOLOTL_GFX_METAL)
    return [CAMetalLayer class];
#else
    return [CAEAGLLayer class];
#endif
}
@end

static const int kAudioBufferCount = 3;
static const int kAudioFramesPerBuffer = 512;

@interface AxolotlViewController () <UIDocumentPickerDelegate> {
    AxolotlRenderView* renderView_;
#if !defined(AXOLOTL_GFX_METAL)
    EAGLContext* eaglCtx_;
    GLuint framebuffer_;
    GLuint colorRenderbuffer_;
    GLuint depthRenderbuffer_;
    GLint backingW_;
    GLint backingH_;
#else
    int backingW_;
    int backingH_;
#endif

    CADisplayLink* displayLink_;
    CFTimeInterval lastTimestamp_;
    BOOL isActive_;
    BOOL isGfxInitialized_;

    UITouch* activeTouch_;

    AudioQueueRef audioQueue_;
    AudioQueueBufferRef audioBuffers_[kAudioBufferCount];
    BOOL audioStarted_;

    std::unique_ptr<IosPlatformBridge> bridge_;
    std::unique_ptr<axolotl::AxolotlApp> app_;
}
- (void)fillAudioBuffer:(AudioQueueBufferRef)buffer;
- (BOOL)presentSaveExport:(NSString*)filename payload:(NSString*)jsonPayload;
- (BOOL)presentSaveImport;
@end

static void audioQueueOutputCallback(void* inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer) {
    (void)inAQ;
    AxolotlViewController* vc = (__bridge AxolotlViewController*)inUserData;
    if (vc) {
        [vc fillAudioBuffer:inBuffer];
    }
}

@implementation AxolotlViewController

- (BOOL)prefersStatusBarHidden {
    return YES;
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskPortrait;
}

- (BOOL)shouldAutorotate {
    return NO;
}

- (void)loadView {
    CGRect bounds = [[UIScreen mainScreen] bounds];
    renderView_ = [[AxolotlRenderView alloc] initWithFrame:bounds];
    renderView_.multipleTouchEnabled = NO;
    renderView_.contentScaleFactor = [[UIScreen mainScreen] scale];

#if !defined(AXOLOTL_GFX_METAL)
    CAEAGLLayer* layer = (CAEAGLLayer*)renderView_.layer;
    layer.opaque = YES;
    layer.drawableProperties = @{
        kEAGLDrawablePropertyRetainedBacking: @NO,
        kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8
    };
#else
    CAMetalLayer* metalLayer = (CAMetalLayer*)renderView_.layer;
    metalLayer.opaque = YES;
#endif

    self.view = renderView_;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    isActive_ = YES;
    isGfxInitialized_ = NO;
    lastTimestamp_ = 0.0;

#if defined(AXOLOTL_GFX_METAL)
    CGFloat sc = renderView_.contentScaleFactor > 0.0 ? renderView_.contentScaleFactor : [[UIScreen mainScreen] scale];
    backingW_ = std::max(1, static_cast<int>(std::lround(renderView_.bounds.size.width * sc)));
    backingH_ = std::max(1, static_cast<int>(std::lround(renderView_.bounds.size.height * sc)));

    CAMetalLayer* metalLayer = (CAMetalLayer*)renderView_.layer;
    if (!axolotl::MetalContext::shared().initWithLayer(metalLayer, backingW_, backingH_)) {
        NSLog(@"[AxolotlFlow] Failed to initialize Metal context");
        return;
    }

    bridge_.reset(new IosPlatformBridge());
    __weak AxolotlViewController* weakSelf = self;
    bridge_->onExportSave = [weakSelf](const std::string& filename, const std::string& payload) -> bool {
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return false;
        NSString* nsFile = [NSString stringWithUTF8String:filename.c_str()];
        NSString* nsPayload = [NSString stringWithUTF8String:payload.c_str()];
        if (!nsFile || !nsPayload) return false;
        return [strongSelf presentSaveExport:nsFile payload:nsPayload] == YES;
    };
    bridge_->onImportSave = [weakSelf]() -> bool {
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return false;
        return [strongSelf presentSaveImport] == YES;
    };
    app_.reset(new axolotl::AxolotlApp(*bridge_));
    isGfxInitialized_ = app_->init(backingW_, backingH_) ? YES : NO;
#else
    eaglCtx_ = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2];
    if (!eaglCtx_ || ![EAGLContext setCurrentContext:eaglCtx_]) {
        NSLog(@"[AxolotlFlow] Failed to create OpenGL ES 2.0 context");
        return;
    }

    bridge_.reset(new IosPlatformBridge());
    __weak AxolotlViewController* weakSelf = self;
    bridge_->onExportSave = [weakSelf](const std::string& filename, const std::string& payload) -> bool {
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return false;
        NSString* nsFile = [NSString stringWithUTF8String:filename.c_str()];
        NSString* nsPayload = [NSString stringWithUTF8String:payload.c_str()];
        if (!nsFile || !nsPayload) return false;
        return [strongSelf presentSaveExport:nsFile payload:nsPayload] == YES;
    };
    bridge_->onImportSave = [weakSelf]() -> bool {
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return false;
        return [strongSelf presentSaveImport] == YES;
    };
    app_.reset(new axolotl::AxolotlApp(*bridge_));

    [self setupFramebuffer];
#endif

    [self setupAudioQueue];
    [self startDisplayLink];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
#if defined(AXOLOTL_GFX_METAL)
    if (!renderView_) return;
    CGFloat sc = renderView_.contentScaleFactor > 0.0 ? renderView_.contentScaleFactor : [[UIScreen mainScreen] scale];
    int w = std::max(1, static_cast<int>(std::lround(renderView_.bounds.size.width * sc)));
    int h = std::max(1, static_cast<int>(std::lround(renderView_.bounds.size.height * sc)));
    if (w != backingW_ || h != backingH_) {
        backingW_ = w;
        backingH_ = h;
        axolotl::MetalContext::shared().resize(backingW_, backingH_);
        if (isGfxInitialized_ && app_) {
            app_->resize(backingW_, backingH_);
        }
    }
#else
    if (eaglCtx_ && [EAGLContext setCurrentContext:eaglCtx_]) {
        [self resizeFramebufferIfNeeded];
    }
#endif
}

#if !defined(AXOLOTL_GFX_METAL)
- (BOOL)setupFramebuffer {
    glGenFramebuffers(1, &framebuffer_);
    glGenRenderbuffers(1, &colorRenderbuffer_);
    glGenRenderbuffers(1, &depthRenderbuffer_);
    return [self resizeFramebufferIfNeeded];
}

- (BOOL)resizeFramebufferIfNeeded {
    if (!eaglCtx_ || !renderView_) return NO;
    [EAGLContext setCurrentContext:eaglCtx_];

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glBindRenderbuffer(GL_RENDERBUFFER, colorRenderbuffer_);
    [eaglCtx_ renderbufferStorage:GL_RENDERBUFFER fromDrawable:(CAEAGLLayer*)renderView_.layer];

    GLint w = 0, h = 0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    if (w <= 0 || h <= 0) return NO;

    if (isGfxInitialized_ && w == backingW_ && h == backingH_) {
        return YES;
    }
    backingW_ = w;
    backingH_ = h;

    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colorRenderbuffer_);

    glBindRenderbuffer(GL_RENDERBUFFER, depthRenderbuffer_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, backingW_, backingH_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRenderbuffer_);

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        NSLog(@"[AxolotlFlow] Incomplete framebuffer: 0x%x", status);
        return NO;
    }

    if (!isGfxInitialized_) {
        isGfxInitialized_ = app_->init(backingW_, backingH_) ? YES : NO;
    } else {
        app_->resize(backingW_, backingH_);
    }
    return isGfxInitialized_;
}
#endif

- (void)setupAudioQueue {
    AudioStreamBasicDescription fmt;
    std::memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate = axolotl::PcmAudioMixer::kSampleRate;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    fmt.mFramesPerPacket = 1;
    fmt.mChannelsPerFrame = 2;
    fmt.mBitsPerChannel = 16;
    fmt.mBytesPerFrame = 4;
    fmt.mBytesPerPacket = 4;

    OSStatus st = AudioQueueNewOutput(&fmt, audioQueueOutputCallback, (__bridge void*)self,
                                      NULL, NULL, 0, &audioQueue_);
    if (st != noErr || !audioQueue_) {
        NSLog(@"[AxolotlFlow] AudioQueueNewOutput failed: %d", (int)st);
        audioQueue_ = NULL;
        return;
    }

    UInt32 bufBytes = kAudioFramesPerBuffer * 4;
    for (int i = 0; i < kAudioBufferCount; ++i) {
        AudioQueueAllocateBuffer(audioQueue_, bufBytes, &audioBuffers_[i]);
        [self fillAudioBuffer:audioBuffers_[i]];
    }
    AudioQueueStart(audioQueue_, NULL);
    audioStarted_ = YES;
}

- (void)fillAudioBuffer:(AudioQueueBufferRef)buffer {
    if (!buffer || !audioQueue_) return;
    int16_t* pcm = static_cast<int16_t*>(buffer->mAudioData);
    int frames = kAudioFramesPerBuffer;
    if (app_ && isGfxInitialized_ && isActive_) {
        app_->renderAudioFrames(pcm, frames);
    } else {
        std::memset(pcm, 0, static_cast<size_t>(frames) * 4u);
    }
    buffer->mAudioDataByteSize = static_cast<UInt32>(frames * 4);
    AudioQueueEnqueueBuffer(audioQueue_, buffer, 0, NULL);
}

- (void)startDisplayLink {
    if (displayLink_) return;
    displayLink_ = [CADisplayLink displayLinkWithTarget:self selector:@selector(onDisplayLink:)];
#if defined(__IPHONE_OS_VERSION_MIN_REQUIRED) && __IPHONE_OS_VERSION_MIN_REQUIRED >= 100000
    displayLink_.preferredFramesPerSecond = 60;
#else
    displayLink_.frameInterval = 1;  // 60 Hz compatible with iOS 8.0+
#endif
    [displayLink_ addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)stopDisplayLink {
    if (!displayLink_) return;
    [displayLink_ invalidate];
    displayLink_ = nil;
    lastTimestamp_ = 0.0;
}

- (void)onDisplayLink:(CADisplayLink*)link {
    if (!isActive_ || !isGfxInitialized_ || !app_) return;
    CFTimeInterval now = link.timestamp;
    float dt = (lastTimestamp_ > 0.0) ? static_cast<float>(now - lastTimestamp_) : (1.0f / 60.0f);
    lastTimestamp_ = now;

#if defined(AXOLOTL_GFX_METAL)
    @autoreleasepool {
        axolotl::MetalContext& ctx = axolotl::MetalContext::shared();
        if (!ctx.beginFrame()) return;
        app_->renderFrame(dt);
        ctx.endFrame();
    }
#else
    if (!eaglCtx_) return;
    if ([EAGLContext currentContext] != eaglCtx_) {
        [EAGLContext setCurrentContext:eaglCtx_];
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    app_->renderFrame(dt);
#ifdef GL_EXT_discard_framebuffer
    static const GLenum kDiscardAttachments[] = { GL_DEPTH_ATTACHMENT };
    glDiscardFramebufferEXT(GL_FRAMEBUFFER, 1, kDiscardAttachments);
#endif
    glBindRenderbuffer(GL_RENDERBUFFER, colorRenderbuffer_);
    [eaglCtx_ presentRenderbuffer:GL_RENDERBUFFER];
#endif
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    if (!app_ || !isGfxInitialized_ || activeTouch_) return;
    UITouch* touch = [touches anyObject];
    if (!touch) return;
    activeTouch_ = touch;
    CGPoint pt = [touch locationInView:renderView_];
    CGFloat sc = renderView_.contentScaleFactor;
    app_->onTouchDown(static_cast<float>(pt.x * sc), static_cast<float>(pt.y * sc));
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    if (!app_ || !isGfxInitialized_ || !activeTouch_) return;
    if ([touches containsObject:activeTouch_]) {
        CGPoint pt = [activeTouch_ locationInView:renderView_];
        CGFloat sc = renderView_.contentScaleFactor;
        app_->onTouchDragged(static_cast<float>(pt.x * sc), static_cast<float>(pt.y * sc));
    }
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    if (!app_ || !isGfxInitialized_ || !activeTouch_) return;
    if ([touches containsObject:activeTouch_]) {
        CGPoint pt = [activeTouch_ locationInView:renderView_];
        CGFloat sc = renderView_.contentScaleFactor;
        activeTouch_ = nil;
        app_->onTouchUp(static_cast<float>(pt.x * sc), static_cast<float>(pt.y * sc));
    }
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self touchesEnded:touches withEvent:event];
}

- (void)handleAppWillResignActive {
    isActive_ = NO;
    activeTouch_ = nil;
    [self stopDisplayLink];
    if (audioQueue_ && audioStarted_) {
        AudioQueuePause(audioQueue_);
        audioStarted_ = NO;
    }
#if defined(AXOLOTL_GFX_METAL)
    axolotl::MetalContext::shared().waitIdle();
#endif
    if (app_ && isGfxInitialized_) {
        app_->onPause();
        [[NSUserDefaults standardUserDefaults] synchronize];
    }
}

- (void)handleAppDidBecomeActive {
    isActive_ = YES;
    if (app_ && isGfxInitialized_) {
        app_->onResume();
    }
    if (audioQueue_ && !audioStarted_) {
        AudioQueueStart(audioQueue_, NULL);
        audioStarted_ = YES;
    }
    [self startDisplayLink];
}

- (void)handleAppWillTerminate {
    isActive_ = NO;
    [self stopDisplayLink];
    if (audioQueue_) {
        AudioQueueStop(audioQueue_, true);
        AudioQueueDispose(audioQueue_, true);
        audioQueue_ = NULL;
    }
#if defined(AXOLOTL_GFX_METAL)
    axolotl::MetalContext::shared().waitIdle();
    if (app_) {
        app_->shutdown();
    }
    axolotl::MetalContext::shared().shutdown();
#else
    if (eaglCtx_ && [EAGLContext setCurrentContext:eaglCtx_]) {
        if (app_) {
            app_->shutdown();
        }
        if (framebuffer_) { glDeleteFramebuffers(1, &framebuffer_); framebuffer_ = 0; }
        if (colorRenderbuffer_) { glDeleteRenderbuffers(1, &colorRenderbuffer_); colorRenderbuffer_ = 0; }
        if (depthRenderbuffer_) { glDeleteRenderbuffers(1, &depthRenderbuffer_); depthRenderbuffer_ = 0; }
        [EAGLContext setCurrentContext:nil];
    }
#endif
    [[NSUserDefaults standardUserDefaults] synchronize];
}

- (BOOL)presentSaveExport:(NSString*)filename payload:(NSString*)jsonPayload {
    NSString* safeName = (filename.length > 0) ? filename : @"axolotl-flow-save.json";
    NSString* tmpPath = [NSTemporaryDirectory() stringByAppendingPathComponent:safeName];
    NSError* err = nil;
    if (![jsonPayload writeToFile:tmpPath atomically:YES encoding:NSUTF8StringEncoding error:&err]) {
        return NO;
    }
    NSURL* fileUrl = [NSURL fileURLWithPath:tmpPath];
    __weak AxolotlViewController* weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return;
        UIActivityViewController* activity = [[UIActivityViewController alloc] initWithActivityItems:@[fileUrl]
                                                                             applicationActivities:nil];
        activity.completionWithItemsHandler = ^(UIActivityType activityType, BOOL completed, NSArray* returnedItems, NSError* activityError) {
            (void)activityType;
            (void)returnedItems;
            (void)activityError;
            dispatch_async(dispatch_get_main_queue(), ^{
                AxolotlViewController* innerSelf = weakSelf;
                if (innerSelf && innerSelf->app_) {
                    innerSelf->app_->onSaveExportCompleted(completed ? true : false);
                }
            });
        };
        if ([activity respondsToSelector:@selector(popoverPresentationController)] && activity.popoverPresentationController) {
            activity.popoverPresentationController.sourceView = strongSelf.view;
            CGRect bounds = strongSelf.view.bounds;
            activity.popoverPresentationController.sourceRect = CGRectMake(bounds.size.width * 0.78f, 44.0f, 44.0f, 44.0f);
        }
        [strongSelf presentViewController:activity animated:YES completion:nil];
    });
    return YES;
}

- (BOOL)presentSaveImport {
    __weak AxolotlViewController* weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        AxolotlViewController* strongSelf = weakSelf;
        if (!strongSelf) return;
        NSArray<NSString*>* utis = @[@"public.json", @"public.plain-text", @"public.text", @"public.data"];
        UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:utis
                                                                                                        inMode:UIDocumentPickerModeImport];
        picker.delegate = strongSelf;
        if ([picker respondsToSelector:@selector(setAllowsMultipleSelection:)]) {
            picker.allowsMultipleSelection = NO;
        }
        [strongSelf presentViewController:picker animated:YES completion:nil];
    });
    return YES;
}

- (void)handlePickedSaveUrl:(NSURL*)url {
    if (!app_) return;
    if (!url) {
        app_->onSaveImportCompleted(false, "");
        return;
    }
    BOOL scoped = [url startAccessingSecurityScopedResource];
    NSError* err = nil;
    NSData* data = [NSData dataWithContentsOfURL:url options:0 error:&err];
    if (scoped) {
        [url stopAccessingSecurityScopedResource];
    }
    if (!data || data.length == 0 || data.length > (2u * 1024u * 1024u)) {
        app_->onSaveImportCompleted(false, "");
        return;
    }
    NSString* str = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (!str || str.length == 0) {
        app_->onSaveImportCompleted(false, "");
        return;
    }
    const char* utf8 = [str UTF8String];
    app_->onSaveImportCompleted(utf8 != nullptr, utf8 ? std::string(utf8) : std::string());
}

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    (void)controller;
    [self handlePickedSaveUrl:(urls.count > 0 ? urls[0] : nil)];
}

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentAtURL:(NSURL*)url {
    (void)controller;
    [self handlePickedSaveUrl:url];
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    (void)controller;
    if (app_) {
        app_->onSaveImportCompleted(false, "");
    }
}

- (void)dealloc {
    [self handleAppWillTerminate];
}

@end
