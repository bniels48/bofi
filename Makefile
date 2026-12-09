PREFIX ?= /usr/local
CXXFLAGS ?= -Os

bofi: bofi.cpp
	$(CXX) -std=c++17 -fPIC $(CXXFLAGS) $< -o $@ $$(pkg-config --cflags --libs Qt6Widgets Qt6DBus)

install: bofi
	install -Dm755 bofi $(DESTDIR)$(PREFIX)/bin/bofi

clean:
	rm -f bofi

.PHONY: install clean
