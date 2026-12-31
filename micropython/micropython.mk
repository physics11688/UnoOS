# UnoOS as a MicroPython user module (the unix port, for tests).
UNOOS_MOD := $(USERMOD_DIR)
UNOOS_DIR := $(patsubst %/,%,$(dir $(USERMOD_DIR)))
SRC_USERMOD += $(UNOOS_MOD)/module.c
SRC_USERMOD_CXX += $(UNOOS_MOD)/shell.cpp $(addprefix $(UNOOS_DIR)/UnoOS/,kernel.cpp editor.cpp learning.cpp runtime.cpp files.cpp programs.cpp)
CFLAGS_USERMOD += -I$(UNOOS_MOD) -DUNOOS_FILES=1 -DMICROPY_PY_OS_DUPTERM=1
CXXFLAGS_USERMOD += -I$(UNOOS_MOD) -I$(UNOOS_DIR)/UnoOS -I$(UNOOS_DIR)/integration -std=gnu++17 -DUNOOS_FILES=1
LIBS_USERMOD += -lstdc++
