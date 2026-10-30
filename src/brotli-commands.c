//   ____  __   __        ______        __
//  / __ \/ /__/ /__ ___ /_  __/__ ____/ /
// / /_/ / / _  / -_|_-<_ / / / -_) __/ _ \
// \____/_/\_,_/\__/___(@)_/  \__/\__/_// /
//  ~~~ oldes.huhuman at gmail.com ~~~ /_/
//
// Project: Rebol/Brotli extension
// SPDX-License-Identifier: MIT
// ===========================================================================
// Command implementations of the Rebol/Brotli extension.
//
// One function per command; the enum, the declarations, the dispatch table
// and the `_init` handler are all generated from brotli.reb. COMMAND, ARG_*,
// OPT_SERIES, FRM_IS_HANDLE, RETURN_ERROR, RETURN_HANDLE and APPEND_STRING
// come from reb-ext-common.h, pulled in by gen-brotli.h.
//

#include "gen-brotli.h"
#include <stdio.h> // snprintf, used by the APPEND_STRING macro in BrotliHandle_mold

static const REBYTE* ERR_INVALID_HANDLE = (const REBYTE*)"Invalid Brotli encoder or decoder handle!";
static const REBYTE* ERR_NO_DECODER     = (const REBYTE*)"Failed to create Brotli decoder!";
static const REBYTE* ERR_NO_ENCODER     = (const REBYTE*)"Failed to create Brotli encoder!";
static const REBYTE* ERR_NO_COMPRESS    = (const REBYTE*)"Failed to compress using the Brotli encoder!";
static const REBYTE* ERR_NO_DECOMPRESS  = (const REBYTE*)"Failed to decompress using the Brotli decoder!";


//== allocators ================================================================

static void* BrotliDefaultAllocFunc(void *opaque, size_t size) {
	return RL_MEM_ALLOC(opaque, size);
}
static void BrotliDefaultFreeFunc(void *opaque, void *address) {
	RL_MEM_FREE(opaque, address);
}


//== handle callbacks =========================================================

int BrotliHandle_mold(REBHOB *hob, REBSER *str) {
	size_t len;
	if (!str) return 0;
	SERIES_TAIL(str) = 0;
	APPEND_STRING(str, "0#%lx", (unsigned long)(uintptr_t)hob->handle);
	return (int)len;
}

int BrotliEncHandle_free(void *hndl) {
	if (!hndl) return 0;
	REBHOB *hob = (REBHOB*)hndl;
	BrotliEncoderState *encoder = (BrotliEncoderState*)hob->handle;
	debug_print("release encoder: %p ser: %p is referenced: %i\n", encoder, hob->series, IS_MARK_HOB(hob) != 0);
	if (encoder) {
		BrotliEncoderDestroyInstance(encoder);
		hob->handle = NULL;
	}
	UNMARK_HOB(hob);
	return 0;
}

int BrotliDecHandle_free(void *hndl) {
	if (!hndl) return 0;
	REBHOB *hob = (REBHOB*)hndl;
	BrotliDecoderState *decoder = (BrotliDecoderState*)hob->handle;
	debug_print("release decoder: %p is referenced: %i\n", decoder, IS_MARK_HOB(hob) != 0);
	if (decoder) {
		BrotliDecoderDestroyInstance(decoder);
		hob->handle = NULL;
	}
	UNMARK_HOB(hob);
	return 0;
}

int BrotliEncHandle_get_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	// Both encoder fields are write-only (Brotli has no parameter getter).
	return PE_BAD_SELECT;
}

int BrotliEncHandle_set_path(REBHOB *hob, REBCNT word, REBCNT *type, RXIARG *arg) {
	BrotliEncoderState *encoder = (BrotliEncoderState*)hob->handle;
	BrotliEncoderParameter param;

	switch (RL_FIND_WORD(Brotli_arg_words, word)) {
	case W_BROTLI_ARG_MODE:      param = BROTLI_PARAM_MODE;      break;
	case W_BROTLI_ARG_SIZE_HINT: param = BROTLI_PARAM_SIZE_HINT; break;
	default:
		return PE_BAD_SET;
	}
	if (*type != RXT_INTEGER) return PE_BAD_SET_TYPE;
	BrotliEncoderSetParameter(encoder, param, (uint32_t)arg->uint64);
	return PE_OK;
}


//== helpers ===================================================================

static void expand_and_copy(REBSER *buffer, const uint8_t *data, REBLEN size) {
	debug_print("out_size: %u ", size);
	if (size > 0 && data != NULL) {
		REBLEN tail = SERIES_TAIL(buffer);
		RL_EXPAND_SERIES(buffer, tail, size);
		// Reset tail after expand
		SERIES_TAIL(buffer) = tail;
		// Copy encoded data to the output buffer.
		COPY_MEM(BIN_TAIL(buffer), data, size);
		SERIES_TAIL(buffer) += size;
	}
}


//== commands ==================================================================

COMMAND cmd_brotli_version(RXIFRM *frm, void *ctx) {
	u32 encver = (u32)BrotliEncoderVersion();

	RXA_TYPE(frm, 1) = RXT_TUPLE;
	RXA_TUPLE(frm, 1)[0] = (encver >> 24) & 0xFF;
	RXA_TUPLE(frm, 1)[1] = (encver >> 12) & 0xFFF;
	RXA_TUPLE(frm, 1)[2] =  encver        & 0xFFF;
	RXA_TUPLE_LEN(frm, 1) = 3;
	return RXR_VALUE;
}

int CompressBrotli(const REBYTE *input, REBLEN len, REBCNT level, REBSER **output, REBINT *error) {
	size_t available_out = 0;
	size_t available_in = len;
	size_t total_out = 0;
	size_t max_size;
	BROTLI_BOOL res;
	REBYTE *bin;

	if (level == NO_LIMIT) level = 6;

	// Keeping the encoder state in Rebol's handle, so it is released in case of Rebol exceptions.
	BrotliEncoderState *encoder = BrotliEncoderCreateInstance(BrotliDefaultAllocFunc, BrotliDefaultFreeFunc, NULL);
	REBHOB *hob = RL_MAKE_HANDLE_CONTEXT(Handle_BrotliEncoder);
	if (!encoder || !hob) {
		trace("Failed to create the Brotli encoder!");
		if (encoder) BrotliEncoderDestroyInstance(encoder);
		return FALSE;
	}
	hob->handle = encoder;

	// Set compression quality (0-11)
	BrotliEncoderSetParameter(encoder, BROTLI_PARAM_QUALITY, MAX(0, MIN(11, level)));
	BrotliEncoderSetParameter(encoder, BROTLI_PARAM_SIZE_HINT, len);
	max_size = BrotliEncoderMaxCompressedSize(len);
	debug_print("max_size: %zu quality: %u\n", max_size, level);
	if (max_size > MAX_I32) {
		BrotliEncHandle_free(hob);
		return FALSE;
	}
	if (*output == NULL) {
		*output = RL_MAKE_BINARY((REBLEN)max_size);
	}
	bin = BIN_TAIL(*output);
	available_out = SERIES_REST(*output);
	// compress..
	res = BrotliEncoderCompressStream(
			encoder, BROTLI_OPERATION_FINISH,
			&available_in,  &input,
			&available_out, &bin, &total_out);
	debug_print("result: %u available_in: %zu available_out: %zu total_out: %zu\n", res, available_in, available_out, total_out);
	SERIES_TAIL(*output) = (REBLEN)total_out;

	while (BrotliEncoderHasMoreOutput(encoder)) {
		trace("more data");
		size_t size = 0; // all data
		const uint8_t* bin_out = BrotliEncoderTakeOutput(encoder, &size);
		expand_and_copy(*output, bin_out, (REBLEN)size);
	}
	// cleanup..
	BrotliEncHandle_free(hob);
	return res;
}

int DecompressBrotli(const REBYTE *input, REBLEN len, REBLEN limit, REBSER **output, REBINT *error) {
	BrotliDecoderResult res;
	REBU64 out_len = (limit != NO_LIMIT) ? limit : (REBU64)len * 2;

	// Keeping the decoder state in Rebol's handle, so it is released in case of Rebol exceptions.
	BrotliDecoderState *decoder = BrotliDecoderCreateInstance(BrotliDefaultAllocFunc, BrotliDefaultFreeFunc, NULL);
	REBHOB *hob = RL_MAKE_HANDLE_CONTEXT(Handle_BrotliDecoder);
	if (!decoder || !hob) {
		trace("Failed to create the Brotli decoder!");
		if (decoder) BrotliDecoderDestroyInstance(decoder);
		return FALSE;
	}
	hob->handle = decoder;

	if (out_len == 0) {
		// Return empty binary.
		*output = RL_MAKE_BINARY(1);
		return TRUE;
	}
	if (out_len > MAX_I32) out_len = MAX_I32;
	*output = RL_MAKE_BINARY((REBLEN)out_len);

	size_t input_size  = len;
	size_t output_size = SERIES_AVAIL(*output);
	size_t total_size  = 0;
	const uint8_t *nextIn = input;
	uint8_t *nextOut = BIN_HEAD(*output);

	while (1) {
		debug_print("output_size: %zu\n", output_size);
		res = BrotliDecoderDecompressStream(
			decoder,
			&input_size,  &nextIn,
			&output_size, &nextOut, &total_size);

		debug_print("DECODE result: %u available_in: %zu available_out: %zu total_out: %zu\n", res, input_size, output_size, total_size);
		if (res == BROTLI_DECODER_RESULT_ERROR
		 || res == BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT) goto error;

		if (BrotliDecoderIsFinished(decoder) || (limit != NO_LIMIT && total_size > limit)) {
			break;  // Decompression finished
		}

		// If the output buffer is full, resize it
		if (output_size == 0 && (limit == NO_LIMIT || limit < total_size)) {
			SERIES_TAIL(*output) = (REBLEN)total_size;
			RL_EXPAND_SERIES(*output, AT_TAIL, SERIES_REST(*output));
			SERIES_TAIL(*output) = (REBLEN)total_size;
			nextOut = BIN_TAIL(*output);  // Move the output pointer to the correct position
			output_size = SERIES_AVAIL(*output);
		}
	}

	if (limit != NO_LIMIT && total_size > limit) total_size = limit;

	SERIES_TAIL(*output) = (REBLEN)total_size;
	return TRUE;

error:
	*error = (REBINT)BrotliDecoderGetErrorCode(decoder);
	return FALSE;
}

COMMAND cmd_brotli_compress(RXIFRM *frm, void *ctx) {
	REBSER *data    = RXA_SERIES(frm, 1);
	REBINT index    = RXA_INDEX(frm, 1);
	REBFLG ref_part = RXA_REF(frm, 2);
	REBLEN length   = SERIES_TAIL(data) - index;
	REBINT level    = RXA_REF(frm, 4) ? RXA_INT32(frm, 5) : 6;
	REBSER *output  = NULL;
	REBINT  error   = 0;

	if (ref_part) length = (REBLEN)MAX(0, MIN(length, RXA_INT64(frm, 3)));

	if (!CompressBrotli((const REBYTE*)BIN_SKIP(data, index), length, (REBCNT)level, &output, &error)) {
		RETURN_ERROR(ERR_NO_COMPRESS);
	}

	RXA_SERIES(frm, 1) = output;
	RXA_TYPE(frm, 1) = RXT_BINARY;
	RXA_INDEX(frm, 1) = 0;
	return RXR_VALUE;
}

COMMAND cmd_brotli_decompress(RXIFRM *frm, void *ctx) {
	REBSER *data    = RXA_SERIES(frm, 1);
	REBINT index    = RXA_INDEX(frm, 1);
	REBFLG ref_part = RXA_REF(frm, 2);
	REBI64 length   = SERIES_TAIL(data) - index;
	REBI64 limit    = RXA_REF(frm, 4) ? RXA_INT64(frm, 5) : NO_LIMIT;
	REBSER *output  = NULL;
	REBINT  error   = 0;

	if (ref_part) length = MAX(0, MIN(length, RXA_INT64(frm, 3)));
	if (length < 0 || length > MAX_I32) {
		RETURN_ERROR(ERR_NO_DECOMPRESS);
	}

	if (!DecompressBrotli((const REBYTE*)BIN_SKIP(data, index), (REBLEN)length, (REBLEN)limit, &output, &error)) {
		RETURN_ERROR(ERR_NO_DECOMPRESS);
	}

	RXA_SERIES(frm, 1) = output;
	RXA_TYPE(frm, 1) = RXT_BINARY;
	RXA_INDEX(frm, 1) = 0;
	return RXR_VALUE;
}

COMMAND cmd_brotli_make_encoder(RXIFRM *frm, void *ctx) {
	REBINT level = RXA_REF(frm, 1) ? RXA_INT32(frm, 2) : 6;

	REBHOB *hob = RL_MAKE_HANDLE_CONTEXT(Handle_BrotliEncoder);
	if (hob == NULL) RETURN_ERROR(ERR_NO_ENCODER);

	BrotliEncoderState *encoder = BrotliEncoderCreateInstance(BrotliDefaultAllocFunc, BrotliDefaultFreeFunc, NULL);
	if (encoder == NULL) RETURN_ERROR(ERR_NO_ENCODER);
	debug_print("enc: %p\n", encoder);

	BrotliEncoderSetParameter(encoder, BROTLI_PARAM_QUALITY, MAX(0, MIN(11, level)));
	hob->handle = encoder;
	RETURN_HANDLE(hob);
}

COMMAND cmd_brotli_make_decoder(RXIFRM *frm, void *ctx) {
	REBHOB *hob = RL_MAKE_HANDLE_CONTEXT(Handle_BrotliDecoder);
	if (hob == NULL) RETURN_ERROR(ERR_NO_DECODER);

	BrotliDecoderState *decoder = BrotliDecoderCreateInstance(BrotliDefaultAllocFunc, BrotliDefaultFreeFunc, NULL);
	if (decoder == NULL) RETURN_ERROR(ERR_NO_DECODER);
	debug_print("dec: %p\n", decoder);

	hob->handle = decoder;
	RETURN_HANDLE(hob);
}

COMMAND cmd_brotli_write(RXIFRM *frm, void *ctx) {
	REBHOB *hob       = RXA_HANDLE(frm, 1);
	REBSER *data      = OPT_SERIES(2);
	REBINT index      = RXA_INDEX(frm, 2);
	REBOOL ref_flush  = RXA_REF(frm, 3);
	REBOOL ref_finish = RXA_REF(frm, 4);
	const uint8_t *inp = NULL;
	uint8_t *out = NULL;
	size_t size = 0;
	size_t available_out = 0;
	size_t available_in = 0;
	REBLEN tail;
	REBSER *buffer;

	if (hob->handle == NULL || !(hob->sym == Handle_BrotliEncoder || hob->sym == Handle_BrotliDecoder)) {
		RETURN_ERROR(ERR_INVALID_HANDLE);
	}

	buffer = hob->series;

	if (!data) {
		if (!buffer) return RXR_NONE;
		tail = SERIES_TAIL(buffer);
		available_out = SERIES_REST(buffer) - tail;
		out = BIN_SKIP(buffer, tail);
		ref_finish = TRUE;
	}
	else {
		available_in = SERIES_TAIL(data) - index;
		if (buffer == NULL) {
			buffer = hob->series = RL_MAKE_BINARY((REBLEN)available_in);
		}
		tail = SERIES_TAIL(buffer);
		inp  = BIN_SKIP(data, index);
		available_out = SERIES_REST(buffer) - tail;

		if (available_out < available_in) {
			RL_EXPAND_SERIES(buffer, tail, SERIES_REST(buffer));
			SERIES_TAIL(buffer) = tail;
			available_out = SERIES_REST(buffer) - tail;
		}
		out = BIN_SKIP(buffer, tail);
		debug_print("input length: %zu available_out: %zu \n", available_in, available_out);
	}

	if (hob->sym == Handle_BrotliEncoder) {
		BrotliEncoderState *state = (BrotliEncoderState*)hob->handle;
		BrotliEncoderOperation op = ref_flush ? BROTLI_OPERATION_FLUSH : BROTLI_OPERATION_PROCESS;
		if (ref_finish) op = BROTLI_OPERATION_FINISH;

		BROTLI_BOOL res = BrotliEncoderCompressStream(
				state, op,
				&available_in,  data ? &inp : NULL,
				&available_out, &out, 0);
		debug_print("ENCODE result: %u available_in: %zu available_out: %zu \n", res, available_in, available_out);
		if (!res) RETURN_ERROR(ERR_NO_COMPRESS);
		SERIES_TAIL(buffer) = SERIES_REST(buffer) - (REBLEN)available_out;
		while (BrotliEncoderHasMoreOutput(state)) {
			size = 0; // all data
			const uint8_t* bin_out = BrotliEncoderTakeOutput(state, &size);
			expand_and_copy(buffer, bin_out, (REBLEN)size);
		}
	}
	else {
		BrotliDecoderState *state = (BrotliDecoderState*)hob->handle;

		BrotliDecoderResult res = BrotliDecoderDecompressStream(
				state,
				&available_in,  &inp,
				&available_out, &out, 0);
		debug_print("DECODE result: %u available_in: %zu available_out: %zu\n", res, available_in, available_out);
		if (res == BROTLI_DECODER_RESULT_ERROR) RETURN_ERROR(ERR_NO_DECOMPRESS);
		SERIES_TAIL(buffer) = SERIES_REST(buffer) - (REBLEN)available_out;
		while (BrotliDecoderHasMoreOutput(state)) {
			size = 0; // all data
			const uint8_t* bin_out = BrotliDecoderTakeOutput(state, &size);
			expand_and_copy(buffer, bin_out, (REBLEN)size);
		}
	}

	debug_print("tail: %u\n", SERIES_TAIL(buffer));

	if (ref_flush || ref_finish) {
		// Make copy of the buffer (for safety reasons).
		REBLEN out_tail = SERIES_TAIL(buffer);
		REBSER *output = RL_MAKE_BINARY(out_tail);
		COPY_MEM(BIN_HEAD(output), BIN_HEAD(buffer), out_tail);
		SERIES_TAIL(output) = out_tail;

		// Reset tail of the buffer, so it may be reused.
		SERIES_TAIL(buffer) = 0;

		// Return the new binary
		RXA_SERIES(frm, 1) = output;
		RXA_TYPE(frm, 1) = RXT_BINARY;
		RXA_INDEX(frm, 1) = 0;
	}
	return RXR_VALUE;
}

COMMAND cmd_brotli_read(RXIFRM *frm, void *ctx) {
	REBHOB *hob = RXA_HANDLE(frm, 1);
	REBSER *buffer;

	if (hob->handle == NULL || !(hob->sym == Handle_BrotliEncoder || hob->sym == Handle_BrotliDecoder)) {
		RETURN_ERROR(ERR_INVALID_HANDLE);
	}

	if (!(buffer = hob->series)) return RXR_NONE;

	REBLEN tail = SERIES_TAIL(buffer);
	size_t size;
	size_t available_in = 0;
	size_t available_out = SERIES_REST(buffer) - tail;
	uint8_t *out = BIN_TAIL(buffer);

	// Make sure to flush all input data when compressing.
	// For decompression, all data should be already available in the buffer.
	if (hob->sym == Handle_BrotliEncoder) {
		BrotliEncoderState *state = (BrotliEncoderState*)hob->handle;
		if (!BrotliEncoderIsFinished(state)) {
			BROTLI_BOOL res = BrotliEncoderCompressStream(
					state, BROTLI_OPERATION_FLUSH,
					&available_in,  NULL,
					&available_out, &out, 0);
			if (!res) RETURN_ERROR(ERR_NO_COMPRESS);
			SERIES_TAIL(buffer) = SERIES_REST(buffer) - (REBLEN)available_out;
			while (BrotliEncoderHasMoreOutput(state)) {
				size = 0;
				const uint8_t* bin_out = BrotliEncoderTakeOutput(state, &size);
				expand_and_copy(buffer, bin_out, (REBLEN)size);
			}
			debug_print("tail: %u\n", SERIES_TAIL(buffer));
		}
	}

	// Make copy of the buffer (for safety reasons).
	tail = SERIES_TAIL(buffer);
	REBSER *output = RL_MAKE_BINARY(tail);
	COPY_MEM(BIN_HEAD(output), BIN_HEAD(buffer), tail);
	SERIES_TAIL(output) = tail;

	// Reset tail of the buffer, so it may be reused.
	SERIES_TAIL(buffer) = 0;

	// Return the new binary
	RXA_SERIES(frm, 1) = output;
	RXA_TYPE(frm, 1) = RXT_BINARY;
	RXA_INDEX(frm, 1) = 0;
	return RXR_VALUE;
}
