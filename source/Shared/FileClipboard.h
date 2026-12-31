#pragma once
#include <juce_core/juce_core.h>

// Puts a FILE (not text) on the system clipboard, so Ctrl+V in a DAW or Explorer pastes it.
// Windows only; elsewhere it returns false. Message thread.
namespace fileclipboard
{
    bool copyFile (const juce::File& file);
}
