# Manual técnico — ft_irc

Explica como o programa funciona, pela ordem em que executa, e função a função. Referências no formato `ficheiro:função`.

## 1. Visão geral

O projeto tem dois executáveis:

| Binário | Código | O que faz |
|---|---|---|
| `ircserv` | `Server/`, `Utils/` | Servidor IRC. Um processo, uma thread, `poll()` sobre sockets não-bloqueantes. |
| `ircbot` | `Bot/`, `Utils/` | Cliente IRC simples que fica em `#bot` e responde a `!ping` e `!help`. |

Componentes do servidor:

```text
main.cpp ──► Server ──┬─► Client   (uma ligação: buffers, identidade, estado de registo)
                      ├─► Channel  (membros, operadores, convites, tópico, modos)
                      ├─► Message  (parser de uma linha IRC)
                      └─► Utils    (numeric replies, validações, helpers)
```

Ideia central: o `Server` guarda `map<fd, Client>` e `map<nome, Channel>`. Cada `Client` tem um **buffer de entrada** (o que chegou mas ainda não é uma linha completa) e um **buffer de saída** (o que falta enviar). O `poll()` diz quando se pode ler ou escrever.

## 2. Ordem de execução do servidor

```text
main()
 ├─ valida argumentos (nº, porta, password)
 ├─ instala sinais (SIGPIPE ignorado; SIGINT/SIGQUIT → flag)
 └─ Server::Server → Server::init → Server::run
        └─ ciclo: poll() → para cada fd com evento:
              ├─ fd == socket de escuta ─► acceptNewClient
              ├─ POLLIN em cliente ─────► handleClientRead
              │                             └─ Client::insert → Server::extractMessage
              │                                  └─ Client::extractMessage (1 linha)
              │                                  └─ Message::parse
              │                                  └─ checkComands → handleXxx
              │                                        └─ sendToClient → Client::textMe
              ├─ POLLOUT ───────────────► handleClientWrite (send)
              └─ POLLHUP/POLLERR ───────► disconnectClient
        └─ sai do ciclo quando reciveSignal = 1 → "Shutting down server" → destrutor
```

### Passo a passo

1. **`main`** verifica que há exatamente 2 argumentos, que a porta é numérica entre 1 e 65535 e que a password não é vazia ou só espaços. Ignora `SIGPIPE` (escrever num socket fechado não mata o processo) e liga `SIGINT`/`SIGQUIT` a `Server::signalHandler`.
2. **`Server::init`** cria o socket TCP, ativa `SO_REUSEADDR`, põe-no em modo não-bloqueante, faz `bind` (todas as interfaces) e `listen`, e regista-o no vetor `pollFds`.
3. **`Server::run`** repete até chegar um sinal: atualiza `POLLOUT` conforme haja dados por enviar, chama `poll()` (bloqueia sem timeout), e trata cada fd.
4. **Nova ligação** → `acceptNewClient`: `accept`, não-bloqueante, cria `Client`, guarda o IP, adiciona ao `pollFds`.
5. **Dados recebidos** → `handleClientRead`: `recv` até 1023 bytes, acrescenta ao buffer do cliente e chama `extractMessage`. Se `recv` devolve ≤ 0, o cliente fechou: `disconnectClient`.
6. **Linha completa** → `Message::parse` separa comando e parâmetros; `checkComands` chama o `handleXxx`.
7. **Resposta** → `sendToClient` junta o texto ao buffer de saída do cliente e liga `POLLOUT`; no ciclo seguinte `handleClientWrite` faz `send` e desliga `POLLOUT` quando o buffer esvazia.
8. **Fim** → `Ctrl+C` ativa a flag; o ciclo sai, o destrutor fecha todos os fds.

### Fluxo de registo

Um cliente só é "registado" quando tem **PASS correta + NICK + USER (com real name)**. A ordem não importa. Cada comando chama `tryRegisterWelcome`, que envia `001`–`004` uma única vez, quando a última peça chega. Antes disso, só `PASS`, `NICK`, `USER`, `PING` e `QUIT` são aceites; o resto recebe `451`.

## 3. `Server/main.cpp`

| Função | O que faz |
|---|---|
| `parsePort(str, port)` | Aceita só dígitos (máx. 5) e devolve `true` se o valor está em 1–65535. |
| `isPasswordEmpty(pwd)` | `true` se vazia ou só espaços. |
| `main` | Ver passo 1 acima. Cria `Server`, chama `init` e `run`, e apanha exceções (`Error: ...`, código 1). |

## 4. `Server/Server.cpp`

### Ciclo de vida e rede

| Função | O que faz |
|---|---|
| `Server(password, port)` | Guarda password e porta; `serverSocket = -1`. |
| `~Server` | Limpa `clients` e fecha todos os fds de `pollFds`. |
| `init` | Cria/configura/liga o socket de escuta (passo 2). Lança exceção se falhar (`bind failure: ...`). |
| `run` | Ciclo principal com `poll()` (passo 3). Em cada volta sincroniza `POLLOUT` com o buffer de saída de cada cliente. Trata `POLLHUP`/`POLLERR` (desconecta), `POLLIN` (aceitar/ler) e `POLLOUT` (escrever). Quando um cliente é removido, faz `--i` porque o vetor encolheu. |
| `signalHandler(sig)` | Só põe `reciveSignal = 1` (`volatile sig_atomic_t`). |
| `addNewSocket(fd)` | Constrói um `pollfd` com `POLLIN`. |
| `acceptNewClient` | Aceita a ligação, torna o socket não-bloqueante, cria o `Client`, guarda o IP e adiciona ao `pollFds`. |
| `handleClientRead(index)` | `recv` → buffer do cliente → `extractMessage`. Devolve `false` se o cliente foi removido. |
| `handleClientWrite(index)` | `send` do buffer de saída com `MSG_DONTWAIT`; apaga só o que foi enviado (envio parcial é normal). Erro de `send` → desconecta. |
| `disconnectClient(index)` | Remove o cliente dos canais (`removeClientFromServer`), fecha o fd e retira-o de `clients` e `pollFds`. |

### Leitura e despacho

| Função | O que faz |
|---|---|
| `extractMessage(fd)` | Enquanto o `Client` tiver uma linha completa: ignora linhas vazias ou com `\0`; chama `Message::parse`; se falhar e o comando for desconhecido responde `421` (só a registados); reconstrói o último parâmetro (trailing, depois de ` :`) diretamente da linha original, para preservar espaços; chama `checkComands`; limpa o parser. |
| `checkComands(fd, params)` | Despacha por nome (case-insensitive). `QUIT`, `PING`, `PASS`, `NICK`, `USER` funcionam sempre; se o cliente não está registado, o resto responde `451` (exceto `NOTICE`, que é silencioso); depois `PRIVMSG`, `NOTICE`, `INVITE`, `KICK`, `TOPIC`, `MODE`, `PART`, `JOIN`, `NAMES`; senão `421`. |
| `sendToClient(fd, msg)` | Se o fd existe, junta `msg` ao buffer de saída (`Client::textMe`) e liga/desliga `POLLOUT`. É a única via de resposta. |
| `buildClientPrefix(cl)` | Devolve `:nick!user@host`, o prefixo das mensagens retransmitidas. |

### Comandos (`handleXxx`)

| Função | Comportamento |
|---|---|
| `handlePass` | `462` se já registado; `461` sem argumento; `464` se errada; senão marca a password como dada e tenta o welcome. |
| `handleNick` | `431` sem nick; `432` se inválido (`isValidNick`); `433` se em uso; antes do registo só guarda; depois do registo avisa todos os canais e o próprio com `NICK` e muda. |
| `handleUser` | `462` se já registado; `461` se faltam os 4 parâmetros; guarda username, servername e realname. |
| `tryRegisterWelcome(fd, wasRegistered)` | Se o cliente acabou de ficar registado, envia `001` a `004`. |
| `handlePing` | `409` sem argumento; senão `PONG` com o mesmo texto. |
| `handleQuit` | Avisa os canais (`QUIT :razão`), retira o cliente deles (apaga canais vazios) e desconecta. |
| `handleJoin` | Separa a lista de canais e de chaves por vírgula; chama `joinOne` para cada. |
| `joinOne(fd, nome, chave)` | Nome tem de começar por `#` (`403`). Canal novo: cria-o, quem entra é operador, envia `JOIN` + `NAMES`. Canal existente: ignora se já é membro; confere a chave (`475`); `Channel::addMember` verifica limite (`471`) e convite (`473`); em caso de sucesso difunde `JOIN`, manda o tópico (`332`) se existir e a lista de nomes. |
| `handlePart` | Para cada canal da lista: `403` se não existe, `442` se não é membro; difunde `PART`, retira o cliente e apaga o canal se ficou vazio. |
| `handlePrivmsg(fd, params, isNotice)` | `411`/`412` se faltam destino ou texto (silencioso em `NOTICE`); separa os destinos por vírgula e chama `sendPrivmsgTo`. |
| `sendPrivmsgTo(fd, destino, texto, isNotice)` | Monta `:prefixo PRIVMSG destino :texto` (cortada a 512 bytes). Destino `#canal`: `403` se não existe, `404` se o remetente não é membro, senão `sendMultCastMessage` (todos menos o remetente). Destino nick: `401` se não existe, senão entrega. |
| `handleInvite` | Exige `461`, canal existente, remetente membro (`442`) e operador (`482`), destino existente (`401`) e que ainda não esteja no canal (`443`). Regista o convite, avisa o convidado e responde `341`. |
| `handleKick` | Mesmos requisitos de operador; `441` se o alvo não está no canal. Difunde `KICK` (razão por defeito: o nick do alvo), retira o alvo e apaga o canal se vazio. |
| `handleTopic` | Sem texto: devolve `331` (sem tópico) ou `332`. Com texto: tem de ser membro (`442`); `Channel::setTopic` decide se pode (`482` se o canal está em `+t` e não é operador); difunde `TOPIC` via `sendTopicAllClients`. |
| `handleMode` | Ver secção 4.1. |
| `handleNames` | Com argumento: lista cada canal pedido (`353` + `366`; canal inexistente só `366`). Sem argumento: os canais do cliente e `366 *`. |
| `sendNamesReply` (estática) | Monta a lista `@op membro ...` e envia `353` + `366`. |

#### 4.1 `handleMode`

- Só com o canal (`MODE #c`): devolve `324` com os modos atuais (`channelModes`). A chave e o limite só aparecem para membros.
- Com modos: exige operador (`482`). Percorre a string de modos, alternando `+`/`-`, e consome os argumentos (`argIdx`) por ordem:

| Modo | Efeito |
|---|---|
| `i` | Liga/desliga só por convite. |
| `t` | Liga/desliga restrição do tópico a operadores. |
| `k` | `+k chave` define a chave; `-k` remove. Falta de argumento → `461`. |
| `l` | `+l n` define o limite (n > 0); `-l` remove. |
| `o` | `+o nick` / `-o nick` promove/despromove; `401` ou `441` se inválido. |
| outro | `472`. |

No fim difunde uma única mensagem `MODE #c +abc args` só com o que foi aplicado.

### Estado e limpeza

| Função | O que faz |
|---|---|
| `getClientByFd`, `getClientByNick`, `getClientbyName`, `getChannelbyName` | Pesquisas (nicks e canais comparados sem distinguir maiúsculas). |
| `findChannel` (estática) | Procura um canal sem distinguir maiúsculas; devolve `end()` se não existe. |
| `channelModes(nome, isMember)` | Monta a string de modos (`+itkl`) e, se `isMember`, os argumentos da chave e do limite. |
| `eraseChannel(nome)` | Apaga as entradas de modos do canal, limpa convites e membros e remove-o de `channels`. |
| `removeChannelFromServer(canal)` | Limpa convites e membros do canal e desfaz as referências nos clientes. |
| `removeClientFromServer(cl)` | Tira o cliente de todos os canais (avisa os restantes com `QUIT`, apaga vazios) e remove os convites pendentes. |
| `sendNickToAllChannels`, `sendTopicAllClients` | Auxiliares de difusão de `NICK` e `TOPIC`. |

## 5. `Server/Client/Client.cpp`

Representa uma ligação. Guarda `fd`, nick/user/host/realname, as flags de registo (máscara de bits `PASS|NICK|USER|REAL_NAME`), os canais onde está (`my_channels`), os convites recebidos (`inbox`) e os dois buffers.

| Função | O que faz |
|---|---|
| Construtores, cópia, `operator=`, `createClient(fd)` | Inicializam o estado; `createClient` é a fábrica usada pelo servidor. |
| `setNick`, `setUsername`, `setRealName`, `passwordWasProvided` | Guardam o valor e ligam o bit correspondente da máscara de registo. |
| `setServerName`, `setHostname` | Só guardam. |
| `isRegistered` | `true` quando os 4 bits estão ligados. |
| `unRegister` | Põe a máscara a zero. |
| `getNick/User/Host/RealName/ServerName/MyFd/MyChannels/MyInbox` | Getters. |
| `insert(char\|string)` | Acrescenta bytes recebidos ao buffer de entrada. |
| `extractMessage` | Devolve a próxima linha completa (até `\r`, `\n` ou `\r\n`) e remove-a do buffer; devolve vazio se ainda não há linha. Se não há fim de linha e o buffer passa o limite, descarta tudo e ignora o resto dessa linha (proteção contra linhas gigantes). |
| `textMe(str)` | Junta `str` ao buffer de saída (corta mensagens grandes). |
| `getOutputBuffer`, `setOutputBuffer`, `clearOutputBuffer`, `clearInputBuffer` | Acesso e limpeza dos buffers. |
| `registerMyChannel`, `removeChannelFromRegister` | Mantém a lista de canais do cliente. |
| `sendInviteToInbox`, `removeChannelFromInbox` | Mantém a lista de convites do cliente. |

## 6. `Server/Channel/Channel.cpp`

Guarda nome, tópico, chave, limite, bits de modo (`T=1, K=2, O=4, L=8, I=16`) e três conjuntos de `Client*`: `members`, `operators`, `invites`.

| Função | O que faz |
|---|---|
| `createChannel(nome, op)` / construtor | Cria o canal com o criador como membro e operador. |
| `addMember(user)` | Lança exceção se o canal está cheio (`TOO_MANY_MEMBERS`) ou se é `+i` sem convite (`...473`); senão insere o membro, consome o convite e regista o canal no cliente. |
| `addMember(user, pwd)` | Confere a chave se `+k` e chama a versão anterior. (O servidor valida a chave por conta própria em `joinOne`.) |
| `modifyMemberRole(user, promote)` | Promove/despromove um membro a operador. |
| `toggleMode(bit, reverse)` | Liga/desliga um bit de modo. |
| `setTopic(user, texto)` | Permite se é operador ou se é membro e o canal não está em `+t`; senão lança exceção (`482`). |
| `setLimit`, `setPassword`, `setName`, `setModes`, `setTopic(texto)` | Setters simples. |
| `getLimit`, `getName`, `getTopic`, `getPassword`, `getModes` | Getters. |
| `inviteClient(cli)` | Regista o convite no canal e na caixa do cliente. |
| `sendMultCastMessage(remetente, msg)` | Envia a todos os membros menos o remetente. |
| `eraseClient(cli)` | Retira dos membros e dos operadores. |
| `eraseFromInvatation(cli)` | Retira o convite. |
| `clearInviteList`, `clearMemberAndOperatorsList` | Desfazem as referências cruzadas antes de apagar o canal. |
| `hasClient`, `isMember`, `isOperator`, `isInInvites`, `membersSize` | Consultas. |
| `getMembersList`, `getInvitationList`, `getMembersOperatorsList` | Acesso aos conjuntos. |
| `kickMember` | Existe mas não é usado; o `KICK` é feito em `handleKick`. |

## 7. `Server/Message/Message.cpp`

Parser da gramática `comando [parâmetros] [:trailing] CRLF`. Funciona com um tokenizador que avança espaço a espaço.

| Função | O que faz |
|---|---|
| `parse(raw)` | Chama `init`, depois `command`, `params`, `crlf`. Lança `ParserError` se a linha for inválida. |
| `init(raw)` | Prepara o estado; rejeita linhas vazias ou que começam por espaço. |
| `command` | Primeiro token; só letras. Guarda em `_command`. |
| `params` | Recursiva: cada token vira parâmetro; um token que começa por `:` apanha o resto da linha como último parâmetro. |
| `crlf` | Confirma que a linha termina em `\r\n`. |
| `tokenize(flag)` | `Current` devolve o token atual; `Next` avança; `Trailing` devolve o resto da linha. |
| `clear` | Limpa o estado para a próxima linha. |
| `getCommand`, `getParams`, `getRaw` | Getters. |

Nota: o `Server::extractMessage` completa o parser. Como o parser pode falhar com `LF` sem `CR` ou com texto livre, o servidor refaz o último parâmetro a partir da linha original.

## 8. `Utils/Utils.cpp`

| Função | O que faz |
|---|---|
| `ft_atoi(str)` | Converte para `int` com `stringstream`; devolve -1 se não for um número completo. |
| `equalsIgnoreCase(a, b)` | Comparação sem distinguir maiúsculas. |
| `toUpper(str)` | Passa a maiúsculas. |
| `isEmptyText(str)` | `true` se vazio, `"\n"` ou `"\r\n"`. |
| `isSpecialChar(c)` | Caracteres especiais permitidos em nicks: `[ ] \ ` _ ^ { | }`. |
| `isValidNick(nick)` | 1–30 caracteres; começa por letra ou especial; depois letras, dígitos, especiais ou `-`. |
| `nonBlocking(fd)` | `fcntl(F_SETFL, O_NONBLOCK)`; lança exceção se falhar. |
| `formatNumericReply(código, nick, arg1, arg2)` | Monta `:irc.webserver.c++98 NNN nick ...\r\n` com o texto fixo de cada código (`NumericReplies` em `Utils.hpp`). |

## 9. Bónus: `Bot/`

Ordem de execução do `ircbot`:

```text
main() ── valida args ── Bot(password, port) ── init() ── run()
```

| Função | O que faz |
|---|---|
| `main` (`Bot/main.cpp`) | Valida os argumentos (como o servidor), ignora `SIGPIPE` e corre `init` e `run`. Erros → `Error: ...`, código 1. |
| `Bot::init` | Abre um socket TCP, liga a `127.0.0.1:porta` e envia de uma vez `PASS`, `NICK bot`, `USER bot 0 * :bot` e `JOIN #bot`. |
| `Bot::run` | Ciclo bloqueante de `recv`. Se chega `464`, lança `Password incorrect`. Se a linha contém `PRIVMSG #bot :!ping` responde `Pong!`; se contém `!help`, lista os comandos. Termina quando o servidor fecha a ligação. |
| `~Bot` | Fecha o socket. |

## 10. Pontos de atenção

- **`+t` por defeito:** ao criar um canal, o servidor regista-o em `topicRestricted` (por isso `MODE #c` mostra `+t`), mas o bit `T` do `Channel` não é ligado. Resultado: até alguém fazer `MODE +t`, qualquer membro consegue mudar o tópico.
- **Modos duplicados:** o estado dos modos vive no `Channel` (bits) e no `Server` (`channelKeys`, `channelLimits`, `topicRestricted`, `inviteOnly`). Qualquer alteração tem de atualizar os dois sítios.
- **Mapa `sendBuffers` sem uso:** o `Server` declara `sendBuffers` mas o envio usa o buffer de saída do `Client`.
- **Código morto:** `Channel::kickMember`, `Channel::addMember(user, pwd)` e vários setters não são chamados pelo servidor.
- **Bot:** só vê o texto bruto recebido (procura `PRIVMSG #bot :!ping` dentro do pacote), não faz parsing IRC.
