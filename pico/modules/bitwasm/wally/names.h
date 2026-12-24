/* bitwasm-signer's hash functions, renamed: ccan's inside libwally have the same names and other arguments */
#define sha256 signer_sha256
#define sha256_init signer_sha256_init
#define sha256_update signer_sha256_update
#define sha256_final signer_sha256_final
#define sha256d_final signer_sha256d_final
#define sha512_init signer_sha512_init
#define sha512_update signer_sha512_update
#define sha512_final signer_sha512_final
#define ripemd160 signer_ripemd160
#define hash160 signer_hash160
