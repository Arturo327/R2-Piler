# Librería estándar R2 — make -C std
#
# Requiere haber compilado el compilador en la raíz (`make`).
# Cada módulo .r2 se compila una vez con `-m .` para generar su .r2i en
# este directorio; los programas importan desde aquí.
# `import "std"` da acceso plano a todo bajo std::; los módulos de dominio
# (core, io, str, math, sort) para quien solo necesita una parte.

R2P ?= ../build/r2p
CC  = gcc
LDLIBS = -lm
BUILD = build
MODULES = core io str math sort std
R2IF = $(MODULES:%=%.r2i)

# Módulos con cuerpo: además del .r2i generan código que hay que enlazar.
IMPL = core io str sort std
IMPOBJ = $(IMPL:%=$(BUILD)/%.o)

.PHONY: all ifaces check-ifaces demo example libc_extras libc-extras \
	r2_layer libc_more leaks run test clean

all: $(BUILD)/demo $(BUILD)/from_app $(BUILD)/libc_extras \
	$(BUILD)/r2_layer $(BUILD)/libc_more

$(BUILD):
	mkdir -p $(BUILD)

# Genera el .r2i versionado y un .s en build/.
$(R2IF): %.r2i: %.r2 | $(BUILD)
	$(R2P) $< -o $(BUILD)/$*.s -m .

ifaces: $(R2IF)

# Los .o se compilan desde el mismo .s que produce el .r2i.
$(IMPOBJ): $(BUILD)/%.o: %.r2
	$(R2P) $< -o $(BUILD)/$*.s -m .
	$(CC) -c $(BUILD)/$*.s -o $@

# Regenera en un temporal y compara con los versionados (detecta drift).
check-ifaces:
	@sh check_ifaces.sh $(MODULES)

$(BUILD)/demo: demo.r2 $(R2IF) $(IMPOBJ)
	$(R2P) $< -o $(BUILD)/demo.s -n
	$(CC) $(BUILD)/demo.s $(IMPOBJ) -o $@ $(LDLIBS)

$(BUILD)/from_app: examples/from_app.r2 $(R2IF) $(IMPOBJ)
	$(R2P) $< -p . -n -o $(BUILD)/from_app.s
	$(CC) $(BUILD)/from_app.s $(IMPOBJ) -o $@ $(LDLIBS)

$(BUILD)/libc_extras: examples/libc_extras.r2 $(R2IF) $(IMPOBJ)
	$(R2P) $< -p . -n -o $(BUILD)/libc_extras.s
	$(CC) $(BUILD)/libc_extras.s $(IMPOBJ) -o $@ $(LDLIBS)

$(BUILD)/r2_layer: examples/r2_layer.r2 $(R2IF) $(IMPOBJ)
	$(R2P) $< -p . -n -o $(BUILD)/r2_layer.s
	$(CC) $(BUILD)/r2_layer.s $(IMPOBJ) -o $@ $(LDLIBS)

$(BUILD)/libc_more: examples/libc_more.r2 $(R2IF) $(IMPOBJ)
	$(R2P) $< -p . -n -o $(BUILD)/libc_more.s
	$(CC) $(BUILD)/libc_more.s $(IMPOBJ) -o $@ $(LDLIBS)

demo: $(BUILD)/demo
	$(BUILD)/demo

example: $(BUILD)/from_app
	$(BUILD)/from_app

libc_extras libc-extras: $(BUILD)/libc_extras
	$(BUILD)/libc_extras

r2_layer: $(BUILD)/r2_layer
	$(BUILD)/r2_layer

libc_more: $(BUILD)/libc_more
	$(BUILD)/libc_more

# Opcional: valgrind sobre los dos ejemplos de la capa R2.
leaks: $(BUILD)/r2_layer $(BUILD)/libc_more
	@valgrind --leak-check=full --error-exitcode=9 ./build/r2_layer
	@valgrind --leak-check=full --error-exitcode=9 ./build/libc_more

run test: check-ifaces demo example libc_extras r2_layer libc_more
	@echo "std: todas las pruebas pasaron (exit 0)"

clean:
	rm -rf $(BUILD) $(R2IF)
