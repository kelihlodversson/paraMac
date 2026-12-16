# Included after the pinned pTOS Makefile. The test peer uses GEM libraries.
obj/paramac-scene.tos: $(PARAMAC_SOURCE)/tests/ptos_scene.c $(PTLIBC_CRT) \
                      obj/libaes/libaes.so $(LIBAES_BINDINGS) $(PTLIBC_SHARED_DIR)/libc.so
	$(LDSO_CC) $(LDSO_APP_LDFLAGS) $(LDSO_CLIENT_CFLAGS) -Iinclude -Iobj -Ilib/gemlib \
	  -o $@ $(PTLIBC_CRT) $< $(LIBAES_BINDINGS) -Lobj/libaes -laes $(PTLIBC_LINK)
