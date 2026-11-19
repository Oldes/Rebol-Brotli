Rebol [
    title: "Rebol/Brotli extension CI test"
]

print ["Running test on Rebol build:" mold to-block system/build]
system/options/quiet: false
system/options/log/rebol: 4

;; make sure that we load a fresh extension
try [system/modules/brotli: none]

if modules-dir: get-env 'REBOL_MODULES_DIR [
    system/options/modules: to-real-file modules-dir
    ls (system/options/modules)
]

;; import the extension
brotli: import 'brotli

print as-yellow "Content of the module..."
? brotli

print ["Brotli version:" brotli/version]


errors: 0
file: %src/rebol-extension.h ;; File to use as a source to compress.
data: read/binary file       ;; raw bytes, no deline, no decoding
sha1: checksum data 'sha1

;-----------------------------------------------------------------------
print-hline
print as-yellow "Basic de/compression."
bin1: compress data 'br    ;; Using Rebol's native compress function.
bin2: brotli/compress data ;; Using extension compress command.
unless all [
    sha1 == checksum decompress bin1 'br 'sha1
    sha1 == checksum brotli/decompress bin2 'sha1
][
    print as-red "Decompressed output is not same!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Basic de/compression using various qualities."
for quality 0 11 1 [
    unless all [
        time: dt [bin: brotli/compress/level data :quality]
        print ["  quality:" quality "^-compressed size:" length? bin "time:" time]
        equal? data brotli/decompress bin
    ][
        print [as-red "Failed to compress using quality:" quality]
        ++ errors
    ]
]

print as-yellow "Using short input..."
short-text: "X"
for quality 0 11 1 [
    unless all [
        bin: brotli/compress/level short-text :quality
        equal? short-text to string! brotli/decompress bin
    ][
        print [as-red "Failed to de/compress short text using quality:" quality]
        ++ errors
    ]
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Compress using streaming API."
unless all [
    handle? enc: brotli/make-encoder
    ? enc
    none?   brotli/read  :enc      ;; reading from encoder without data returns none
    handle? brotli/write :enc data ;; feed some data
    bin3:   brotli/write :enc none ;; finish using none value
    print ["compressed size:" length? bin3]
    sha1 == checksum decompress bin3 'br 'sha1
][
    print as-red "Failed to compress using streaming API!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Streaming using short inputs."
unless all [
    enc: brotli/make-encoder
    brotli/write :enc "Hello"
    brotli/write :enc " "
    brotli/write :enc "Brotli"
    bin1: brotli/read :enc
    bin2: brotli/write/finish :enc " from Rebol!"
    str: to string! brotli/decompress join bin1 bin2
    ? str
    equal? str "Hello Brotli from Rebol!"

    dec: brotli/make-decoder
    brotli/write :dec bin1
    brotli/write :dec bin2
    str: to string! brotli/read :dec
    ? str
    equal? str "Hello Brotli from Rebol!"
][
    print as-red "Failed to compress/decompress short inputs using streaming API!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Streaming decoder with output much larger than input."
big: append/dup copy "" "Hello Brotli!! " 10000
bin: brotli/compress/level big 11 ;; 150000 bytes -> a few dozen
unless all [
    ;; finishing at once must grow the output buffer, not fail
    dec: brotli/make-decoder
    equal? big to string! brotli/write/finish :dec :bin
    ;; the same, when the stream is finished using none
    dec: brotli/make-decoder
    handle? brotli/write :dec :bin
    equal? big to string! brotli/write :dec none
    ;; an empty input is not an error
    dec: brotli/make-decoder
    handle? brotli/write :dec #{}
][
    print as-red "Failed to decompress large output using streaming API!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Streaming encoder with output larger than its buffer."
random/seed 1
noise: make binary! 200000 ;; incompressible input
loop 200000 [append noise random 255]
unless all [
    ;; the buffer is sized for the first tiny input, so it must grow...
    enc: brotli/make-encoder
    handle? brotli/write :enc "X"
    bin: brotli/write/finish :enc :noise
    equal? join #{58} noise brotli/decompress bin
    ;; ...also when the pending output is collected using read
    enc: brotli/make-encoder
    handle? brotli/write :enc "X"
    handle? brotli/write :enc :noise
    bin1: brotli/read :enc
    bin2: brotli/write/finish :enc #{}
    equal? join #{58} noise brotli/decompress join bin1 bin2
    ;; a repeated flush with no new input is not an error
    enc: brotli/make-encoder
    handle? brotli/write :enc "Hello"
    bin1: brotli/read :enc
    empty? brotli/read :enc
    bin2: brotli/write/finish :enc #{}
    equal? "Hello" to string! brotli/decompress join bin1 bin2
][
    print as-red "Failed to compress large output using streaming API!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Compression level of streaming encoder."
;; Written at once, with the same size hint `compress` uses, an encoder
;; must produce the same output as `compress`.
for quality 0 11 1 [
    enc: brotli/make-encoder/level quality
    enc/size-hint: length? data
    unless equal? brotli/write/finish :enc data  brotli/compress/level data quality [
        print [as-red "Wrong compression level of streaming encoder using quality:" quality]
        ++ errors
    ]
]
unless all [
    ;; the default level is 6, and out of range levels are clamped to 0..11
    enc: brotli/make-encoder
    enc/size-hint: length? data
    equal? brotli/write/finish :enc data  brotli/compress/level data 6
    enc: brotli/make-encoder/level -5
    enc/size-hint: length? data
    equal? brotli/write/finish :enc data  brotli/compress/level data 0
    enc: brotli/make-encoder/level 20
    enc/size-hint: length? data
    equal? brotli/write/finish :enc data  brotli/compress/level data 11
][
    print as-red "Wrong default or clamped compression level of streaming encoder!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Default and clamped compression level of compress."
unless all [
    ;; without /level the default level 6 is used
    equal? brotli/compress data  brotli/compress/level data 6
    (length? brotli/compress data) < length? data
    ;; out of range levels are clamped to 0..11
    equal? brotli/compress/level data 20  brotli/compress/level data 11
][
    print as-red "Wrong default or clamped compression level of compress!"
    ++ errors
]

;-----------------------------------------------------------------------
print-hline
print as-yellow "Compress and decompress files in chunks."

compress-file: function[file][
    src: open/read file                 ;; input file
    out: open/new/write join file %.br  ;; output file
    enc: brotli/make-encoder/level 6    ;; initialize Brotli encoder
    enc/size-hint: size? src
    enc/mode: 1 ;= text input
    chunk-size: 65536
    while [not finish][
        chunk: copy/part src chunk-size
        ;; If length of the chunk is less than chunk-size,
        ;; it must be the last chunk and we can finish the stream.
        finish: chunk-size > length? chunk
        ;; Flush output after each chunk.
        write out brotli/write/flush/:finish :enc :chunk
    ]
    close src
    close out
]
decompress-file: function[file][
    src: open/read file                 ;; input file
    dec: brotli/make-decoder            ;; initialize Brotli decoder
    chunk-size: 65536
    while [not empty? chunk: copy/part src chunk-size][
        brotli/write :dec :chunk
    ]
    close src
    brotli/read :dec
]

unless all [
    compressed-file: compress-file :file
    print ["compressed size:" size? compressed-file]
    equal? data decompress-file :compressed-file
][
    print as-red "Failed to compress & decompress file."
    ++ errors
]
delete compressed-file

;-----------------------------------------------------------------------
if find system/schemes 'http [
    print-hline
    print as-yellow "Validate, that support is newly mentioned in HTTP requests."
    if none? attempt [
        ? system/schemes/http/headers/Accept-Encoding
        find system/schemes/http/headers/Accept-Encoding ",br"
    ][
        print as-red "Brotli not found in the HTTP's Accept-Encoding."
        ++ errors
    ]
]
;-----------------------------------------------------------------------
print-hline

prin as-yellow "TEST RESULT: "
print either errors == 0 [as-green "OK"][as-red "FAILED!"]
quit/return errors
