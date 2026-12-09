# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Projeto

`ft_irc` (currículo 42): servidor IRC em **C++98** (`-std=c++98 -Wall -Wextra -Werror`), com um bot bónus. Um único processo, I/O não-bloqueante com `poll()`, sem threads.

## Comandos

```bash
make            # compila ircserv
make bonus      # compila ircserv + ircbot
make re         # fclean + all
./ircserv <port> <password>
nc -C localhost 6667   # teste manual (PASS/NICK/USER, depois JOIN etc.)
```

Não há suite de testes nem linter no repositório (`test_irc.py` e `*test*` estão no `.gitignore`).

## Estado atual do repositório (importante)

O código foi reorganizado de `_inc/` + `_src/` (apagados no working tree) para pastas por componente: `Server/`, `Utils/`, `Bot/`. O Makefile já usa os novos caminhos tanto para o servidor como para o bot (`make bonus` compila).

- `INCLUDES` está definido no Makefile mas **não é passado** ao `CXXFLAGS`; os includes funcionam por caminhos relativos (`#include "../Utils/Utils.hpp"`).
- Os `.o` vão para `obj/` (espelha a árvore de fontes; ignorado pelo git, apagado por `make clean`).

## Arquitetura

- **`Server/Server.{hpp,cpp}`** — classe central (~1100 linhas). Detém `clients` (`map<fd, Client>`), `channels` (`map<nome, Channel>`), o vetor `pollFds`. A saída fica no buffer de cada `Client` (`textMe`/`getOutputBuffer`), escrita via `POLLOUT` em `handleClientWrite` (o mapa `Server::sendBuffers` não é usado). Fluxo: `run()` → `poll()` → `handleClientRead` → `extractMessage(fd)` (acumula no buffer do `Client`, separa por CRLF, tolera mensagens parciais) → `Message::parse` → `checkComands(fd, params)` despacha para `handleXxx` (PASS, NICK, USER, JOIN, PART, PRIVMSG/NOTICE, KICK, INVITE, TOPIC, MODE, NAMES, PING, QUIT). Respostas passam sempre por `sendToClient`, que enfileira no buffer de saída do cliente.
- **Estado dos modos de canal duplicado**: além de `Channel`, o `Server` guarda mapas/sets próprios (`channelKeys`, `channelLimits`, `topicRestricted`, `inviteOnly`) indexados pelo nome do canal. Ao criar/apagar canais (`eraseChannel`, `removeChannelFromServer`) estes têm de ser mantidos em sincronia.
- **`Server/Client/`** — estado de uma ligação (fd, nick/user, flags de autenticação/registo, buffer de entrada).
- **`Server/Channel/`** — membros, operadores, convidados, tópico.
- **`Server/Message/`** — parser de linhas IRC (comando + `Params = vector<string>`, trailing com `:`); erros via `Message::ParserError`.
- **`Utils/`** — helpers partilhados pelo servidor e pelo bot, incluindo a construção de numeric replies/erros.
- **`Bot/`** — cliente IRC autónomo (`ircbot`), liga-se ao servidor, junta-se a `#bot` e responde a `!ping` / `!help`. Só partilha `Utils` com o servidor.
- **Shutdown**: `SIGINT`/`SIGQUIT` põem a flag `Server::reciveSignal` (`volatile sig_atomic_t`), que termina o loop de `run()`.

## Convenções

- Respostas ao utilizador e comentários da conversa em português.
- Nomes existentes têm typos que fazem parte da API interna (`reciveSignal`, `checkComands`, `getClientbyName`); não os renomeies sem pedido.
- Estilo 42: tabs, cabeçalho Norminette-like nos ficheiros, `# define` com espaço nos include guards.
