.PHONY: build-host test host-test lint qnx

build-host:
	./scripts/build_host.sh

qnx:
	./scripts/build_qnx.sh --arch $(or $(ARCH),x86_64)

host-test:
	$(MAKE) -C qnx host-test

lint:
	.venv/bin/ruff check .
	cd host/dashboard && npm run typecheck

test: host-test lint
	.venv/bin/python -m pytest -q
