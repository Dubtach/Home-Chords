#include "FileClipboard.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shlobj.h>
 #include <cwchar>

namespace fileclipboard
{
    bool copyFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return false;

        const juce::String path = file.getFullPathName();
        const size_t chars = static_cast<size_t> (path.length()) + 2;   // the path, its end, and the list's end
        const size_t bytes = sizeof (DROPFILES) + chars * sizeof (wchar_t);

        HGLOBAL memory = GlobalAlloc (GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
        if (memory == nullptr)
            return false;

        auto* drop = static_cast<DROPFILES*> (GlobalLock (memory));
        if (drop == nullptr) { GlobalFree (memory); return false; }

        drop->pFiles = sizeof (DROPFILES);
        drop->fWide = TRUE;
        wchar_t* list = reinterpret_cast<wchar_t*> (reinterpret_cast<char*> (drop) + sizeof (DROPFILES));
        std::wcsncpy (list, path.toWideCharPointer(), static_cast<size_t> (path.length()));
        GlobalUnlock (memory);

        bool ok = false;
        if (OpenClipboard (nullptr))
        {
            EmptyClipboard();
            ok = SetClipboardData (CF_HDROP, memory) != nullptr;   // the clipboard owns the memory now
            CloseClipboard();
        }

        if (! ok)
            GlobalFree (memory);

        return ok;
    }
}

#elif ! JUCE_MAC

namespace fileclipboard
{
    bool copyFile (const juce::File&) { return false; }
}

#endif   // (macOS: FileClipboard.mm)
