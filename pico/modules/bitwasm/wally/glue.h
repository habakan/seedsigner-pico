#ifndef WALLY_GLUE_H
#define WALLY_GLUE_H

#include <stddef.h>
#include "plan.h"

struct wally_tx;

/* What libwally allocates from until the next call; NULL for backend.c's own small heap. Nothing may be live */
void signer_wally_heap(void *mem, size_t size);
/* The plan's transaction, valid until the next call and as long as the plan */
const struct wally_tx *signer_wally_tx(const plan_t *p);

#endif
