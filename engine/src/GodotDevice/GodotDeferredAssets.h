// OpenBFME. GPL-3.0.
//
// Platform/Port layer (WebAssembly): while a match's client frame runs, the draw modules ask here whether a state's model, clips and textures are already
// on this computer (BFME2WebFS), and keep their present look until the I/O worker has them. Retail and the desktop build read them from the disk at once;
// in the browser that read stopped the whole game for the download (100 .. 1500 ms each). The simulation never asks: its own reads stay as they are.
#pragma once

class DeferredAssetsScope
{
public:
	DeferredAssetsScope();
	~DeferredAssetsScope();
	DeferredAssetsScope(const DeferredAssetsScope &) = delete;
	DeferredAssetsScope &operator=(const DeferredAssetsScope &) = delete;

	// Called once per render frame. A read of the logic thread runs on the main thread (Emscripten's file system lives there), so a block that was not
	// downloaded yet stopped the picture. Before its reads the logic thread now waits for the download itself, as long as the main thread draws; the
	// bytes, and the logic frame they are read in, stay the same.
	static void mainFrameTick();
	static void reset(); ///< a new match: what was found ready before is asked again
};
