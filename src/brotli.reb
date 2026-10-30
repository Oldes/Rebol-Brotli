REBOL [
	Title:   "Rebol Brotli Extension"
	Name:    brotli
	Version: 1.2.1
	Needs:   3.20.5
	Author:  @Oldes
	License: MIT
	Options: [delay]
	Url:     https://github.com/Oldes/Rebol-Brotli
	Exports: []
	Purpose: {
		Brotli (de)compression - one-shot and streaming - plus
		registration of "br" as a compression method usable from
		Rebol's compress/decompress natives and from the HTTP scheme.

		Data only - never evaluated. The C header (gen-brotli.h) and the
		command table (gen-brotli.c) are generated from this file by
		make-extension.r3.
	}
]

;; ---------------------------------------------------------------------------
;; Banner put on top of the generated files.
logo: {//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Brotli extension
// SPDX-License-Identifier: MIT
// =============================================================================
// NOTE: auto-generated file, do not modify!}

;; ---------------------------------------------------------------------------
;; C-side configuration
;;
;; NOTE: the Brotli headers are carried here rather than by `c-include:`.
;; The template only emits `c-include:` inside the `#ifdef REB_EXT` branch,
;; but the encoder/decoder state types are needed in both build modes.
c-header: {
#include "brotli/encode.h"
#include "brotli/decode.h"
#include "brotli/types.h"

#ifndef NO_LIMIT
#define NO_LIMIT ((REBCNT)-1)
#endif

extern REBCNT Handle_BrotliEncoder;
extern REBCNT Handle_BrotliDecoder;

int BrotliHandle_mold(REBHOB *hob, REBSER *ser);

int BrotliEncHandle_free(void *hndl);
int BrotliEncHandle_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg);
int BrotliEncHandle_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg);
int BrotliDecHandle_free(void *hndl);

int CompressBrotli(const REBYTE *input, REBLEN len, REBCNT level, REBSER **output, REBINT *error);
int DecompressBrotli(const REBYTE *input, REBLEN len, REBLEN limit, REBSER **output, REBINT *error);
}

;; ---------------------------------------------------------------------------
;; Handle types. The words of the fields are collected by the generator into
;; the `arg` word list (W_BROTLI_ARG_*), used by the path accessors.
;; The types themselves are registered by hand in brotli.c's Brotli_Init.
handles: [
	brotli-encoder: [
		"Brotli encoder state handle"
		mode        none   integer!  "Tune encoder for specific input. (0-2)"
		size-hint   none   integer!  "Estimated total input size."
	]
	brotli-decoder: [
		"Brotli decoder state handle"
	]
]

;; ---------------------------------------------------------------------------
;; Commands. Order is significant - it fixes the command indices.
;; The `_init` command is injected as the first one by the generator.
commands: [
	version: ["Native Brotli version"]
	compress: [
		"Compress data using Brotli."
		data [binary! any-string!] "Input data to compress."
		/part                      "Limit the input data to a given length."
		 length [integer!]         "Length of input data."
		/level quality [integer!]  "Compression level from 0 to 11."
	]
	decompress: [
		"Decompress data using Brotli."
		data [binary! any-string!] "Input data to decompress."
		/part                      "Limit the input data to a given length."
		 length [integer!]         "Length of input data."
		/size                      "Limit the output size."
		 bytes [integer!]          "Maximum number of uncompressed bytes."
	]

	;; Streaming API
	make-encoder: [
		"Create a new Brotli encoder handle."
		/level quality [integer!] "Compression level from 0 to 11."
	]
	make-decoder: [
		"Create a new Brotli decoder handle."
	]
	write: [
		"Feed data into a Brotli streaming codec."
		codec [handle!] "Brotli encoder or decoder handle."
		data  [binary! any-string! none!] "Data to compress or decompress, or NONE to finish the stream."
		/flush  "Finish the current data block and return the encoded chunk."
		/finish "Encode all remaining input and mark the stream as complete."
	]
	read: [
		"Retrieve pending encoded or decoded data from the stream."
		codec [handle!] "Brotli encoder or decoder handle."
	]
]

;; ---------------------------------------------------------------------------
;; Module body. Registers "br" with the HTTP scheme's Accept-Encoding,
;; the same as the extension being converted did from its init code.
mezzanine: [
	attempt [
		;; Compare whole tokens, so `br` is found at any position
		;; and is not added again when the module body re-evaluates.
		unless find map-each enc split system/schemes/http/headers/Accept-Encoding #"," [trim enc] "br" [
			append system/schemes/http/headers/Accept-Encoding ",br"
		]
	]
]
