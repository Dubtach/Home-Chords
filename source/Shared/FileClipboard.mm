#include "FileClipboard.h"

#if JUCE_MAC
 #import <AppKit/AppKit.h>

namespace fileclipboard
{
    bool copyFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return false;

        NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
        NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
        [pasteboard clearContents];
        return [pasteboard writeObjects: @[ url ]] == YES;
    }
}
#endif
