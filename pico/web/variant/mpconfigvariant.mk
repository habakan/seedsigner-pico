# ASYNCIFY lets a sleep hand control back to the browser and lets the threads' fibers swap
# The signer and WAMR never wait, so asyncify leaves them uninstrumented: smaller and faster code
JSFLAGS += -s ASYNCIFY_REMOVE=@$(VARIANT_DIR)/asyncify_remove.json
JSFLAGS += -s ASYNCIFY -s ASYNCIFY_STACK_SIZE=65536 -s STACK_SIZE=262144 -s ALLOW_MEMORY_GROWTH -s ENVIRONMENT=web
FROZEN_MANIFEST ?= $(VARIANT_DIR)/manifest.py
