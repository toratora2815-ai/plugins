#import <AppKit/AppKit.h>
#import <ServiceManagement/ServiceManagement.h>

static NSString *const appID = @"com.myplugins.ideacatcher";

@interface Launcher : NSObject <NSApplicationDelegate>
@property (strong) NSStatusItem *item;
@property (strong) NSMenuItem *login;
@property BOOL opening;
@end

@implementation Launcher

- (void)alert:(NSString *)message {
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"Idea Catcher";
    alert.informativeText = message;
    [alert runModal];
}

- (void)setLoginEnabled:(BOOL)enabled {
    if (@available(macOS 13.0, *)) {
        SMAppService *service = SMAppService.mainAppService;
        NSError *error = nil;
        if (enabled && service.status != SMAppServiceStatusEnabled && service.status != SMAppServiceStatusRequiresApproval)
            [service registerAndReturnError:&error];
        else if (!enabled)
            [service unregisterAndReturnError:&error];
        self.login.state = service.status == SMAppServiceStatusEnabled ? NSControlStateValueOn : NSControlStateValueOff;
        NSLog(@"Launcher login status: %ld", (long)service.status);
        if (error) [self alert:error.localizedDescription];
        else if (service.status == SMAppServiceStatusRequiresApproval)
            [self alert:@"システム設定の「ログイン項目」で Idea Catcher Launcher を許可してください。"];
    }
}

- (void)toggleLogin:(id)sender {
    [self setLoginEnabled:self.login.state != NSControlStateValueOn];
}

- (void)refresh {
    // 本体には録音状態を表示する電球がある。終了時だけこちらを出す。
    BOOL visible = [NSRunningApplication runningApplicationsWithBundleIdentifier:appID].count == 0;
    if (self.item.visible == visible) return;
    self.item.visible = visible;
    NSLog(@"Launcher bulb visible: %d", self.item.visible);
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object
                        change:(NSDictionary *)change context:(void *)context {
    if (object == NSWorkspace.sharedWorkspace && [keyPath isEqualToString:@"runningApplications"])
        dispatch_async(dispatch_get_main_queue(), ^{ [self refresh]; });
    else
        [super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
}

- (void)openIdea:(NSMenuItem *)sender {
    if (self.opening) return;
    NSWorkspace *workspace = NSWorkspace.sharedWorkspace;
    NSURL *url = [NSBundle.mainBundle.bundleURL.URLByDeletingLastPathComponent URLByAppendingPathComponent:@"Idea Catcher.app"];
    if (![[NSBundle bundleWithURL:url].bundleIdentifier isEqualToString:appID])
        url = [workspace URLForApplicationWithBundleIdentifier:appID];
    if (!url) {
        [self alert:@"Idea Catcher.app が見つかりません。本体を Launcher と同じフォルダに置いてください。"];
        return;
    }
    BOOL record = sender.tag == 1;
    NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
    config.activates = !record;
    if (record) config.arguments = @[@"--background"];
    self.opening = YES;
    [workspace openApplicationAtURL:url configuration:config completionHandler:^(NSRunningApplication *app, NSError *error) {
        dispatch_async(dispatch_get_main_queue(), ^{
            self.opening = NO;
            [self refresh];
            if (error || !app || app.terminated) {
                [self alert:error.localizedDescription ?: @"本体を起動できませんでした。"];
                return;
            }
            if (record)
                [NSDistributedNotificationCenter.defaultCenter postNotificationName:@"com.myplugins.ideacatcher.command"
                    object:@"start" userInfo:nil deliverImmediately:YES];
        });
    }];
}

- (void)showFolder:(id)sender {
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *music = [files URLsForDirectory:NSMusicDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL *folder = [music URLByAppendingPathComponent:@"Idea Catcher" isDirectory:YES];
    NSError *error = nil;
    if (![files createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:&error])
        [self alert:error.localizedDescription];
    else
        [NSWorkspace.sharedWorkspace openURL:folder];
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    self.item = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    self.item.button.image = [NSImage imageWithSystemSymbolName:@"lightbulb" accessibilityDescription:@"Idea Catcher"];
    self.item.button.toolTip = @"Idea Catcher を起動";
    NSMenu *menu = [NSMenu new];
    [menu addItemWithTitle:@"録音する" action:@selector(openIdea:) keyEquivalent:@""].tag = 1;
    [menu addItemWithTitle:@"画面を出す" action:@selector(openIdea:) keyEquivalent:@""];
    [menu addItemWithTitle:@"保存フォルダを開く" action:@selector(showFolder:) keyEquivalent:@""];
    [menu addItem:NSMenuItem.separatorItem];
    if (@available(macOS 13.0, *)) {
        self.login = [menu addItemWithTitle:@"ログイン時に電球を表示" action:@selector(toggleLogin:) keyEquivalent:@""];
        self.login.state = SMAppService.mainAppService.status == SMAppServiceStatusEnabled ? NSControlStateValueOn : NSControlStateValueOff;
    }
    [menu addItemWithTitle:@"電球を終了" action:@selector(terminate:) keyEquivalent:@""];
    for (NSMenuItem *entry in menu.itemArray)
        if (!entry.separatorItem && entry.action != @selector(terminate:)) entry.target = self;
    self.item.menu = menu;
    [NSWorkspace.sharedWorkspace addObserver:self forKeyPath:@"runningApplications" options:0 context:nil];
    [self refresh];
    NSLog(@"Launcher initial bulb visible: %d", self.item.visible);
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--enable-login"]) [self setLoginEnabled:YES];
}
@end

int main() {
    @autoreleasepool {
        NSApplication *application = NSApplication.sharedApplication;
        static Launcher *delegate; delegate = [Launcher new];
        application.delegate = delegate;
        [application run];
    }
    return 0;
}
