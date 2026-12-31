#pragma once
#include <juce_core/juce_core.h>

// Puts a FILE (not text) on the system clipboard, so Ctrl+V / Cmd+V in a DAW, Explorer or Finder pastes it.
// Windows and macOS only; elsewhere it returns false. Message thread.
namespace fileclipboard
{
    bool copyFile (const juce::File& file);
}
