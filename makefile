# MAKEFILE
# Makefile simples para as instruções de compilação do programa

CC = gcc
CFLAGS = -Wall -Wextra -g
LIBS = -lm
TARGET = fatsim
SRC = main.c
PREFIX = /usr/local/bin

.PHONY: all install uninstall clean run help

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LIBS)

install: $(TARGET)
	sudo cp $(TARGET) $(PREFIX)/$(TARGET)
	sudo chmod 755 $(PREFIX)/$(TARGET)
	@echo "Instalado: $(PREFIX)/$(TARGET)"

uninstall:
	sudo rm -f $(PREFIX)/$(TARGET)
	@echo "Removido: $(PREFIX)/$(TARGET)"

clean:
	rm -f $(TARGET) *.o core

run: $(TARGET)
	./$(TARGET)

help:
	@echo "Uso: make [alvo]"
	@echo ""
	@echo "Alvos:"
	@echo "  all        Compila o projeto (padrão)"
	@echo "  install    Instala o binário em $(PREFIX)"
	@echo "  uninstall  Remove o binário de $(PREFIX)"
	@echo "  clean      Remove binários e arquivos temporários"
	@echo "  run        Compila e executa"
	@echo "  help       Exibe esta mensagem"
	@echo ""
	@echo "Variáveis:"
	@echo "  CC         Compilador:  $(CC)"
	@echo "  CFLAGS     Flags:       $(CFLAGS)"
	@echo "  PREFIX     Instalação:  $(PREFIX)"