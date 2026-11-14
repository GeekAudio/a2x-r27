#import "GLKView.h"
#import "angle_api.h"
extern void *a2x_gles_resolve(const char *);
@interface GraphicsDelegate : UIResponder <UIApplicationDelegate, GLKViewDelegate>
@property UIWindow *window;
@property GLKView *graphics;
@end
@implementation GraphicsDelegate
- (void)glkView:(GLKView *)view drawInRect:(CGRect)rect {
    glClearColor(.05,.1,.2,1);glClear(GL_COLOR_BUFFER_BIT);
    void (*scissor)(GLint,GLint,GLsizei,GLsizei)=a2x_gles_resolve("glScissor");
    glEnable(GL_SCISSOR_TEST);scissor(0,0,(GLsizei)view.drawableWidth/2,(GLsizei)view.drawableHeight);
    glClearColor(.1,.8,.25,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
}
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    self.window=[[UIWindow alloc]initWithFrame:UIScreen.mainScreen.bounds];
    UIViewController *controller=[UIViewController new];controller.view.backgroundColor=UIColor.blackColor;
    self.window.rootViewController=controller;
    self.graphics=[[GLKView alloc]initWithFrame:CGRectMake(30,50,320,180) context:[[EAGLContext alloc]initWithAPI:3]];
    self.graphics.delegate=self;[controller.view addSubview:self.graphics];[self.window makeKeyAndVisible];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_main_queue(),^{[self verify];});
    return YES;
}
- (void)verify {
    NSString *directory=[NSBundle.mainBundle objectForInfoDictionaryKey:@"A2XTestEvidencePath"];
    [[NSFileManager defaultManager]createDirectoryAtPath:directory withIntermediateDirectories:YES attributes:nil error:nil];
    BOOL passed=NO;NSString *detail=@"";
    @try {
        [self.graphics display];
        GLuint packBuffer;glGenBuffers(1,&packBuffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,packBuffer);
        glBufferData(GL_PIXEL_PACK_BUFFER,4096,NULL,GL_STATIC_READ);glPixelStorei(GL_PACK_ROW_LENGTH,7);
        UIImage *image=self.graphics.snapshot;
        GLint restoredBuffer=0,restoredRow=0;glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&restoredBuffer);glGetIntegerv(GL_PACK_ROW_LENGTH,&restoredRow);
        if((GLuint)restoredBuffer!=packBuffer || restoredRow!=7) @throw [NSException exceptionWithName:@"GraphicsTest" reason:@"Snapshot did not preserve pixel-pack state" userInfo:nil];
        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);glDeleteBuffers(1,&packBuffer);glPixelStorei(GL_PACK_ROW_LENGTH,0);
        NSInteger width=self.graphics.drawableWidth,height=self.graphics.drawableHeight;
        NSData *pixels=image.CGImage?CFBridgingRelease(CGDataProviderCopyData(CGImageGetDataProvider(image.CGImage))):nil;
        const unsigned char *bytes=pixels.bytes;
        if(!bytes || width<=0 || height<=0) @throw [NSException exceptionWithName:@"GraphicsTest" reason:@"No real drawable pixels" userInfo:nil];
        size_t row=CGImageGetBytesPerRow(image.CGImage);
        const unsigned char *left=bytes+(height/2)*row+(width/4)*4,*right=bytes+(height/2)*row+(3*width/4)*4;
        passed=abs(left[0]-26)<=1 && abs(left[1]-204)<=1 && abs(left[2]-64)<=1 && abs(right[0]-13)<=1 && abs(right[1]-26)<=1 && abs(right[2]-51)<=1;
        detail=[NSString stringWithFormat:@"%ldx%ld left=%u,%u,%u right=%u,%u,%u",width,height,left[0],left[1],left[2],right[0],right[1],right[2]];
        [UIImagePNGRepresentation(image)writeToFile:[directory stringByAppendingPathComponent:@"real-drawable.png"] atomically:YES];
        CGRect frame=self.graphics.frame;frame.size.width+=32;frame.size.height+=16;self.graphics.frame=frame;
        [self.graphics layoutIfNeeded];[self.graphics display];
        passed=passed && self.graphics.drawableWidth>width && self.graphics.drawableHeight>height;
        self.graphics.drawableDepthFormat=GLKViewDrawableDepthFormat24;
        self.graphics.drawableStencilFormat=GLKViewDrawableStencilFormat8;
        self.graphics.drawableMultisample=GLKViewDrawableMultisample4X;
        [self.graphics display];
        passed=passed && self.graphics.drawableWidth>0 && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE && glGetError()==GL_NO_ERROR;
    } @catch(NSException *exception) {passed=NO;detail=exception.description;}
    NSDictionary *result=@{@"passed":@(passed),@"detail":detail,@"screenPresent":@(UIScreen.mainScreen!=nil)};
    [[NSJSONSerialization dataWithJSONObject:result options:NSJSONWritingPrettyPrinted error:nil]writeToFile:[directory stringByAppendingPathComponent:@"result.json"] atomically:YES];
    fprintf(stderr,"GLES VIEW %s %s\n",passed?"PASS":"FAIL",detail.UTF8String);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_SEC),dispatch_get_main_queue(),^{exit(passed?0:1);});
}
@end
int main(int argc,char **argv){@autoreleasepool{return UIApplicationMain(argc,argv,nil,NSStringFromClass(GraphicsDelegate.class));}}
