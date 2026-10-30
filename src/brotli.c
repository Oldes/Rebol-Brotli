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

#include "gen-brotli.h"

#ifdef REB_EXT
// Standalone builds are their own binary and must supply the storage.
// Embedded builds use host-lib.c's definition, declared extern by reb-lib.h.
RL_LIB *RL;
#endif

static char *init_block = BROTLI_EXT_INIT_CODE;

// Symbols of the registered handle types. Declared in the generated header
// (from the spec's `c-header:`), defined here.
REBCNT Handle_BrotliEncoder = 0;
REBCNT Handle_BrotliDecoder = 0;


// Registers the encoder/decoder handle types and the "br" de/compression
// method. Runs when the module body evaluates, so it happens at the same
// point in both build modes - and only on first import under `delay`.
//
// Returns plain TRUE/FALSE, NOT an RXR_* code: RXR_FALSE is 3, which is
// truthy in C. The generated handler maps the result onto RXR_TRUE/RXR_FALSE.
int Brotli_Init(void) {
	REBHSP spec;

	CLEARS(&spec);
	spec.size     = sizeof(void*);
	spec.flags    = HANDLE_REQUIRES_HOB_ON_FREE;
	spec.free     = BrotliEncHandle_free;
	spec.mold     = BrotliHandle_mold;
	spec.get_path = BrotliEncHandle_get_path;
	spec.set_path = BrotliEncHandle_set_path;
	Handle_BrotliEncoder = RL_REGISTER_HANDLE_SPEC((REBYTE*)"brotli-encoder", &spec);

	// The decoder has no path-accessible field, so get_path/set_path stay NULL.
	CLEARS(&spec);
	spec.size     = sizeof(void*);
	spec.flags    = HANDLE_REQUIRES_HOB_ON_FREE;
	spec.free     = BrotliDecHandle_free;
	spec.mold     = BrotliHandle_mold;
	Handle_BrotliDecoder = RL_REGISTER_HANDLE_SPEC((REBYTE*)"brotli-decoder", &spec);

	RL_REGISTER_COMPRESS_METHOD(cb_cast("br"), CompressBrotli, DecompressBrotli);

	return TRUE;
}


#ifdef REB_EXT

/***********************************************************************
**  Standalone extension library
***********************************************************************/

RXIEXT const char *RX_Init(int opts, RL_LIB *lib) {
	REBYTE ver[8];
	RL = lib;
	RL_VERSION(ver);
	debug_print("RX_Init brotli-extension; Rebol v%i.%i.%i\n", ver[1], ver[2], ver[3]);

	if (MIN_REBOL_VERSION > VERSION(ver[1], ver[2], ver[3])) return 0;
	if (!CHECK_STRUCT_ALIGN) {
		trace("CHECK_STRUCT_ALIGN failed!");
		return 0;
	}
	return init_block;
}

RXIEXT int RX_Quit(int opts) {
	return 0;
}

// Reports the RL_API ABI this was built against, so `load-extension`
// can refuse an incompatible host. An absent symbol means ABI 0.
RXIEXT int RX_Abi(void) {
	return RL_ABI_VERSION;
}

// Resolved by name, so the spelling is fixed. The bounds-checked
// dispatcher is generated into gen-brotli.c.
RXIEXT int RX_Call(int cmd, RXIFRM *frm, void *ctx) {
	return Brotli_RX_Call(cmd, frm, ctx);
}

#endif
