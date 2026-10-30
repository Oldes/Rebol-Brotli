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
