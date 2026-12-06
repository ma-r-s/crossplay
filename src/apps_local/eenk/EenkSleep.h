#pragma once

// Sleep-screen cover provider for the eenk interactive fiction app.
//
// When the device goes to sleep from inside an open EENK story and CrossPlay's
// sleep screen is a cover mode (Cover, Cover + Custom, or Cover + Transparent),
// SleepActivity asks here for a 1-bpp BMP exported from the story's @cover
// entry in story.media. Leaving to the Story Library or sleeping from another
// app yields false so normal EPUB/XTC/custom sleep screens stay untouched.

#include <string>

namespace eenksleep {

// True when the device is sleeping from inside EENK with a story open.
bool isActiveStoryOpen();

// Exports the open story's @cover entry (from sibling story.media) into a
// cached top-down 1-bpp BMP and writes its SD path into `outBmpPath`.
// Returns false if not sleeping from an open EENK story or if the story has no
// @cover entry.
bool prepareCoverBmp(std::string& outBmpPath);

// Drops the cached cover key so an updated story.media regenerates cover.bmp.
void invalidateCoverCache();

}  // namespace eenksleep
