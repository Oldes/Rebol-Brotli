//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Brotli extension
// SPDX-License-Identifier: MIT
// ===========================================================================
// Entry points for the Rebol/Brotli extension module.
//
//   REB_EXT defined ... standalone brotli-x64.rebx
//   REB_EXT absent .... compiled into the host
//
// One-time setup lives in Brotli_Init(), called from the generated `_init`
// command when the module body evaluates - not from the entry points, so
// that `Options: [delay]` can postpone it until the module is imported.
//
// The entry points themselves (RX_Init, RX_Quit, RX_Abi, RX_Call of the
// library build, OS_Init_Ext_Brotli of the embedded one) are generated into
// gen-brotli.c.
//

#include "gen-brotli.h"

// Symbols of the registered handle types. Declared in the generated header
// (from the spec's `c-header:`), defined here.
REBCNT Handle_BrotliEncoder = 0;
REBCNT Handle_BrotliDecoder = 0;


// Registers the encoder/decoder handle types and the "br" de/compression
// method. Runs when the module body evaluates, so it happens at the same
// point in both build modes - and only on first import under `delay`.
//
// Returns plain TRUE/FALSE, NOT an RXR_* code: RXR_FALSE is 3, which is
// truthy in C. The generated handler raises an error on FALSE, so the import fails.
int Brotli_Init(void) {
	REBHSP spec;

	CLEARS(&spec);
	spec.size     = sizeof(void*);
	spec.flags    = HANDLE_REQUIRES_HOB_ON_FREE;
	spec.free     = BrotliEncHandle_free;
	spec.mold     = BrotliHandle_mold;
	spec.get_path = BrotliEncHandle_get_path;
	spec.set_path = BrotliEncHandle_set_path;
	Handle_BrotliEncoder = RL_REGISTER_HANDLE_SPEC((REBYTE*)"brotli-encoder", &spec, sizeof(spec));
	if (!IS_HANDLE_REGISTERED(Handle_BrotliEncoder)) return FALSE;

	// The decoder has no path-accessible field, so get_path/set_path stay NULL.
	CLEARS(&spec);
	spec.size     = sizeof(void*);
	spec.flags    = HANDLE_REQUIRES_HOB_ON_FREE;
	spec.free     = BrotliDecHandle_free;
	spec.mold     = BrotliHandle_mold;
	Handle_BrotliDecoder = RL_REGISTER_HANDLE_SPEC((REBYTE*)"brotli-decoder", &spec, sizeof(spec));
	if (!IS_HANDLE_REGISTERED(Handle_BrotliDecoder)) return FALSE;

	RL_REGISTER_COMPRESS_METHOD(cb_cast("br"), CompressBrotli, DecompressBrotli);

	return TRUE;
}