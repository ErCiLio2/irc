# Manual de conceitos — ft_irc

Todos os conceitos necessários para perceber este projeto, do mais básico ao mais específico. Cada secção explica o conceito e diz **onde aparece no código**. Para o fluxo de execução função a função, ver [MANUAL.md](MANUAL.md); para os testes, [TESTING.md](TESTING.md).

Índice: 1. Redes · 2. Sockets · 3. I/O não-bloqueante e `poll()` · 4. Buffers · 5. Sinais · 6. Protocolo IRC · 7. Conceitos de C++98 · 8. Estrutura de dados do projeto · 9. Build · 10. Depuração e testes · 11. Glossário

---

## 1. Redes

### Modelo cliente-servidor
O **servidor** (`ircserv`) fica à espera de ligações. Cada **cliente** (um programa IRC, o `nc` ou o `ircbot`) liga-se a ele. O servidor é quem guarda o estado (quem está ligado, que canais existem) e quem reencaminha as mensagens entre clientes. Os clientes nunca falam diretamente uns com os outros.

### IP, porta e endereço
- **Endereço IP**: identifica uma máquina. O projeto usa **IPv4** (`AF_INET`), por exemplo `127.0.0.1`.
- **`127.0.0.1` (loopback)**: a própria máquina. O bot liga-se sempre aí (`Bot::init`).
- **Porta** (1–65535): identifica um serviço dentro da máquina. É o primeiro argumento do `./ircserv`. Portas abaixo de 1024 normalmente exigem privilégios. `main` rejeita valores fora do intervalo.
- **`INADDR_ANY`**: o servidor aceita ligações em qualquer interface de rede (`Server::init`).

### TCP
Protocolo de transporte usado (`SOCK_STREAM`). Garante que os bytes chegam **por ordem**, **sem perdas** e **sem duplicados**. Atenção ao que **não** garante: **fronteiras de mensagem**. É um *fluxo* de bytes, não uma sequência de pacotes (ver secção 4).

### Byte order
Os números de 16/32 bits viajam em **big-endian** (ordem de rede). `htons()` converte a porta para essa ordem antes de a pôr em `sockaddr_in` (`Server::init`, `Bot::init`). `inet_addr`/`inet_ntoa` convertem entre texto (`"127.0.0.1"`) e o formato binário; o servidor guarda o IP do cliente como *hostname* para o prefixo `nick!user@host`.

---

## 2. Sockets

### Socket e descritor de ficheiro (fd)
Um **socket** é um ponto de comunicação. Em Unix é um **descritor de ficheiro**: um inteiro que o kernel dá ao processo e que se usa com `recv`, `send`, `close`, tal como um ficheiro. O fd é a **chave** de `clients` (`map<int, Client>`) e identifica cada cliente no servidor.

Cada fd consome um recurso limitado e tem de ser fechado (`close`). Esquecer-se disso é um *leak de fd*. O destrutor do `Server` e `disconnectClient` fecham-nos.

### Ciclo de vida do socket no servidor

| Passo | Função | Onde |
|---|---|---|
| Criar | `socket(AF_INET, SOCK_STREAM, 0)` | `Server::init` |
| Opções | `setsockopt(SO_REUSEADDR)` | `Server::init` |
| Modo | `fcntl(O_NONBLOCK)` | `nonBlocking` |
| Ligar a porta | `bind()` | `Server::init` |
| Ouvir | `listen(SOMAXCONN)` | `Server::init` |
| Aceitar | `accept()` → devolve um **novo** fd para esse cliente | `acceptNewClient` |
| Ler | `recv()` | `handleClientRead` |
| Escrever | `send()` | `handleClientWrite` |
| Fechar | `close()` | `disconnectClient` |

Do lado do cliente (o bot) é: `socket()` → `connect()` → `send`/`recv` → `close`.

### Dois tipos de socket no servidor
- **Socket de escuta** (`serverSocket`): só recebe novas ligações. Fica "legível" quando há alguém a ligar-se.
- **Sockets de cliente**: um por ligação aceite. Fica legível quando há dados e gravável quando o kernel tem espaço para enviar.

### `SO_REUSEADDR`
Sem esta opção, depois de terminar o servidor a porta fica ocupada algum tempo (estado `TIME_WAIT`) e um novo arranque falha com `bind failure: Address already in use`. Com ela, pode reiniciar imediatamente. Se outro processo **ainda a usar** a porta, o `bind` falha na mesma (foi o que aconteceu num dos testes).

### `listen` e backlog
`listen(fd, SOMAXCONN)` diz ao kernel quantas ligações pendentes pode manter na fila antes de o programa as aceitar. `SOMAXCONN` é o máximo do sistema.

### Valores de retorno de `recv`/`send`
- `recv > 0`: bytes lidos (pode ser **menos** do que o cliente enviou).
- `recv == 0`: o outro lado fechou a ligação (**fim de ficheiro**). O servidor desconecta o cliente.
- `recv < 0`: erro (num socket não-bloqueante, `EAGAIN` significa "não há nada agora").
- `send` pode enviar **menos** bytes do que pedido (envio parcial). `handleClientWrite` apaga só o que foi enviado.

### `SIGPIPE`
Escrever num socket que o outro lado já fechou faz o kernel enviar `SIGPIPE`, cuja ação por defeito **mata o processo**. `main` faz `signal(SIGPIPE, SIG_IGN)` para que isso vire apenas um erro de `send`.

---

## 3. I/O não-bloqueante e `poll()`

### Bloqueante vs não-bloqueante
- **Bloqueante** (por defeito): `recv` fica parado até haver dados. Com muitos clientes, um cliente lento bloquearia todos os outros.
- **Não-bloqueante** (`O_NONBLOCK`): `recv`/`send`/`accept` voltam logo, mesmo sem dados. O servidor nunca fica parado num só cliente.

O servidor põe **todos** os sockets em modo não-bloqueante (`nonBlocking`). O **bot** usa sockets bloqueantes (só tem uma ligação, por isso não precisa).

### I/O multiplexing
Para atender muitos clientes numa **única thread**, o servidor pergunta ao kernel "qual destes fds está pronto?" e só então faz a operação. É o padrão **event loop** (ciclo de eventos). O projeto não usa threads nem processos filho.

### `poll()`
`poll(fds, n, timeout)` recebe um vetor de `struct pollfd` e bloqueia até um deles ter eventos.

```c
struct pollfd { int fd; short events; short revents; };
```

- **`events`**: o que queremos observar (preenchido por nós).
- **`revents`**: o que aconteceu (preenchido pelo kernel).

| Flag | Significado | Uso no projeto |
|---|---|---|
| `POLLIN` | Há dados para ler (ou nova ligação, no socket de escuta) | Sempre ligada (`addNewSocket`) |
| `POLLOUT` | Pode-se escrever sem bloquear | Só ligada quando o cliente tem dados por enviar |
| `POLLHUP` | O outro lado desligou | → `disconnectClient` |
| `POLLERR` | Erro no socket | → `disconnectClient` |

O timeout é `-1` (espera indefinidamente). `poll` devolve -1 com `errno == EINTR` quando um sinal o interrompe; `run()` trata isso com `continue` (e é assim que um `Ctrl+C` sai do ciclo).

### Porque é que `POLLOUT` só se liga quando há dados?
Um socket quase sempre está pronto para escrita. Se `POLLOUT` estivesse sempre ligado, o `poll` voltaria logo a cada volta e o processo gastaria 100% de CPU. Por isso `sendToClient` liga-o ao enfileirar uma resposta e `handleClientWrite` desliga-o quando o buffer esvazia.

### Remover durante a iteração
`disconnectClient` apaga um elemento do `pollFds` **enquanto o ciclo o percorre**. Por isso `run()` faz `--i` depois de um desconto, para não saltar o elemento seguinte.

### Alternativas
`select` (limite de 1024 fds) e `epoll` (só Linux, mais eficiente com muitos fds). O subject do ft_irc pede `poll()` (ou equivalente).

---

## 4. Buffers

### Porque são necessários
TCP é um fluxo. Uma mensagem pode chegar **partida** (`JOIN ` e depois `#canal\r\n`) ou várias **juntas** num só `recv`. Por isso o servidor nunca assume "um `recv` = um comando".

### Buffer de entrada (por cliente)
`Client::recv_buffer`. `handleClientRead` acrescenta o que leu (`Client::insert`); `Client::extractMessage` devolve **uma linha completa de cada vez** e deixa o resto. Se ainda não há fim de linha, não devolve nada e espera pelo próximo `recv`. É o que permite mensagens partidas e pipelining (várias mensagens num pacote).

**Proteção:** se o buffer crescer sem fim de linha para lá de um limite, é descartado (e a linha é ignorada até ao próximo fim de linha). Evita que um cliente malicioso consuma memória.

### Buffer de saída (por cliente)
`Client::send_buffer`. As respostas são **enfileiradas** (`textMe`) e enviadas quando `POLLOUT` indica que dá. Evita bloquear num cliente lento: se ele não lê, o buffer cresce só para esse cliente, sem parar os outros.

### Envio parcial
`send` pode aceitar só parte. O servidor apaga do buffer só o que foi enviado e tenta de novo no próximo `POLLOUT`.

### Limite de tamanho
O IRC limita cada mensagem a **512 bytes** (incluindo `\r\n`). O servidor corta mensagens longas ao retransmitir (`sendPrivmsgTo`, `Client::textMe`).

---

## 5. Sinais

Um **sinal** é uma notificação assíncrona do sistema operativo ao processo.

| Sinal | Origem | Tratamento |
|---|---|---|
| `SIGINT` | `Ctrl+C` | Põe `reciveSignal = 1`; o ciclo termina e o programa limpa tudo. |
| `SIGQUIT` | `Ctrl+\` | Igual ao `SIGINT`. |
| `SIGPIPE` | Escrita num socket fechado | Ignorado. |

### `volatile sig_atomic_t`
Um *signal handler* pode correr a qualquer momento, no meio de qualquer instrução. Por isso só deve fazer algo muito simples e seguro: escrever numa variável do tipo `sig_atomic_t` (leitura/escrita atómica) marcada `volatile` (o compilador não a pode "otimizar" para um registo). `Server::signalHandler` só faz `reciveSignal = 1`. A limpeza real é feita **fora** do handler, no fluxo normal do programa.

### Porque é que o shutdown é limpo
Como `poll` é interrompido (`EINTR`), o `while (!reciveSignal)` volta a ser avaliado e sai. O destrutor do `Server` fecha os fds. Por isso o `valgrind` não vê leaks.

---

## 6. Protocolo IRC

### O que é
**Internet Relay Chat**: protocolo de texto para conversa em tempo real, descrito nas RFC 1459 e RFC 2812. Os clientes ligam-se a um servidor, escolhem um nick, entram em canais e trocam mensagens.

### Formato de uma mensagem
```text
[:prefixo] COMANDO [parâmetro ...] [:trailing]\r\n
```

| Parte | Significado | Exemplo |
|---|---|---|
| Prefixo | Quem origina a mensagem (o servidor acrescenta-o ao retransmitir) | `:alice!al@127.0.0.1` |
| Comando | Letras (ou 3 dígitos num *numeric reply*) | `PRIVMSG`, `001` |
| Parâmetros | Separados por espaço | `#canal` |
| Trailing | Começa por `:`, pode ter espaços, é sempre o último | `:olá a todos` |
| Terminador | `\r\n` (**CRLF**) | |

O parser (`Message`) segue exatamente esta gramática. O servidor aceita também `\n` sozinho (para facilitar o teste com `nc` sem `-C`).

### CRLF
`\r` (carriage return, `0x0D`) + `\n` (line feed, `0x0A`). É o fim de linha do protocolo. `nc -C` envia CRLF ao premir Enter.

### Registo de uma ligação
Para ser aceite um cliente tem de enviar:
```text
PASS <password>
NICK <nick>
USER <username> <modo> <não-usado> :<nome real>
```
A ordem é livre; quando as três estão satisfeitas o servidor envia o *welcome* (`001`–`004`). Até lá quase todos os comandos são recusados com `451`.

- **`PASS`**: password do servidor (a do `./ircserv`).
- **`NICK`**: alcunha **única** no servidor. Regras: 1–30 caracteres, começa por letra ou caractere especial, depois letras/dígitos/`-`/especiais. Comparado **sem distinguir maiúsculas**.
- **`USER`**: nome de utilizador e nome real. O 2.º parâmetro (modo) é ignorado e o 3.º é guardado como nome do servidor, sem efeito.

### Numeric replies
Respostas do servidor com um **código de 3 dígitos**, no formato `:servidor CÓDIGO nick ...`. Geradas por `formatNumericReply`.

| Famílias | Intervalo | Significado |
|---|---|---|
| Respostas | 001–399 | Informação / sucesso |
| Erros | 400–599 | Falha de um comando |

Os que o projeto usa:

| Código | Nome | Quando |
|---|---|---|
| 001–004 | `RPL_WELCOME`…`RPL_MYINFO` | Registo concluído |
| 324 | `RPL_CHANNELMODEIS` | `MODE #canal` |
| 331 / 332 | `RPL_NOTOPIC` / `RPL_TOPIC` | Consultar tópico |
| 341 | `RPL_INVITING` | `INVITE` com sucesso |
| 353 / 366 | `RPL_NAMREPLY` / `RPL_ENDOFNAMES` | Lista de membros |
| 401 | `ERR_NOSUCHNICK` | Nick inexistente |
| 403 | `ERR_NOSUCHCHANNEL` | Canal inexistente |
| 404 | `ERR_CANNOTSENDTOCHAN` | Enviar sem ser membro |
| 409 | `ERR_NOORIGIN` | `PING` sem argumento |
| 411 / 412 | `ERR_NORECIPIENT` / `ERR_NOTEXTTOSEND` | `PRIVMSG` incompleto |
| 421 | `ERR_UNKNOWNCOMMAND` | Comando desconhecido |
| 431 / 432 / 433 | | Nick em falta / inválido / em uso |
| 441 / 442 / 443 | | Não está no canal / você não está / já está |
| 451 | `ERR_NOTREGISTERED` | Comando antes do registo |
| 461 | `ERR_NEEDMOREPARAMS` | Faltam parâmetros |
| 462 | `ERR_ALREADYREGISTRED` | `PASS`/`USER` repetidos |
| 464 | `ERR_PASSWDMISMATCH` | Password errada |
| 471 / 473 / 475 | | Canal cheio / só por convite / chave errada |
| 472 | `ERR_UNKNOWNMODE` | Modo desconhecido |
| 482 | `ERR_CHANOPRIVSNEEDED` | Precisa de ser operador |

### Canais
Salas de conversa. O nome começa por `#`. Um canal **nasce** quando o primeiro utilizador faz `JOIN` e **desaparece** quando fica vazio. Os nomes não distinguem maiúsculas.

### Operadores
Utilizadores com privilégios num canal (`@` no `NAMES`). Quem cria o canal é operador. Só operadores podem: `KICK`, `INVITE`, `MODE`, e `TOPIC` quando o canal está em `+t`.

### Modos de canal

| Modo | Nome | Efeito |
|---|---|---|
| `i` | invite-only | Só entra quem foi convidado (`INVITE`). |
| `t` | topic | Só operadores mudam o tópico. |
| `k` | key | Exige chave na entrada: `JOIN #c chave`. |
| `o` | operator | `+o nick` dá privilégios; `-o` retira. |
| `l` | limit | Número máximo de membros. |

Em `MODE`, `+` liga e `-` desliga. Vários modos juntam-se: `MODE #c +kl chave 10` (os argumentos são consumidos por ordem).

### Comandos

| Comando | Para quê |
|---|---|
| `PASS`, `NICK`, `USER` | Registo |
| `JOIN`, `PART` | Entrar e sair de canais (aceitam listas com vírgula) |
| `PRIVMSG` | Mensagem a um canal ou utilizador |
| `NOTICE` | Como `PRIVMSG`, mas **nunca gera respostas de erro** (evita ciclos entre bots) |
| `KICK` | Expulsar do canal |
| `INVITE` | Convidar para o canal |
| `TOPIC` | Ver/mudar o tópico |
| `MODE` | Ver/mudar modos do canal |
| `NAMES` | Listar membros |
| `PING` / `PONG` | Verificar que a ligação está viva |
| `QUIT` | Sair do servidor (os canais veem `QUIT :razão`) |

### Difusão (*broadcast*)
Quando alguém faz `JOIN`, `PART`, `MODE`, `TOPIC`, `KICK`, `NICK` ou `QUIT`, o servidor retransmite a mensagem, com o prefixo de quem a originou, a todos os membros relevantes. No `PRIVMSG` o remetente **não** recebe a sua própria mensagem (`sendMultCastMessage`).

### Convite
`INVITE` guarda o cliente numa lista de convites do canal (`invites`) e o canal na caixa do cliente (`inbox`). O convite é consumido quando entra.

---

## 7. Conceitos de C++98

O projeto compila com `-std=c++98`: **não existe** `auto`, `nullptr`, `std::to_string`, lambdas, `for (x : y)`, `unique_ptr`, nem inicialização com `{}`. Os conceitos abaixo são os usados.

### Classes, construtores e destrutores
Cada componente é uma classe (`Server`, `Client`, `Channel`, `Message`, `Bot`). O **construtor** inicializa o estado; o **destrutor** liberta recursos (ex.: `~Server` fecha fds, `~Bot` fecha o socket).

### RAII
*Resource Acquisition Is Initialization*: o recurso (fd, memória) é adquirido no construtor e libertado no destrutor, automaticamente, mesmo quando há exceções. É por isso que `Server a(...)` em `main` limpa tudo ao sair.

### Regra dos três
Se uma classe precisa de destrutor, de construtor de cópia ou de operador de atribuição personalizados, precisa dos três. `Client` define os três porque é copiado para dentro de contentores (`clients[fd] = newClient`). `Channel` define destrutor e construtor de cópia, mas não `operator=` (o compilador gera um por defeito, que serve porque só tem tipos copiáveis). `Server` tem a cópia **privada e sem implementação**, o que proíbe copiá-lo (idioma C++98 de "não copiável").

### Referências, ponteiros e `const`
- `const std::string &` evita copiar strings grandes.
- `Client *` aponta para um cliente que vive no mapa do servidor; os canais guardam `Client*` nos conjuntos `members`, `operators`, `invites`.
- `const` nos métodos (`isOperator() const`) promete não alterar o objeto.

### Contentores da STL usados

| Contentor | Uso |
|---|---|
| `std::map<int, Client>` | `clients`: fd → cliente |
| `std::map<std::string, Channel>` | `channels`: nome → canal |
| `std::set<Client*>` | Membros, operadores e convites de um canal; canais de um cliente |
| `std::set<std::string>` | `topicRestricted`, `inviteOnly` |
| `std::vector<struct pollfd>` | `pollFds` |
| `std::vector<std::string>` (`Params`) | Parâmetros de um comando |

### Iteradores e invalidação
Um iterador/ponteiro pode deixar de ser válido depois de alterar o contentor:
- `vector::erase` invalida os iteradores a partir do ponto apagado (por isso `run()` faz `--i`).
- Em `map` e `set`, apagar um elemento **só** invalida os iteradores para esse elemento; os outros e os ponteiros para os valores mantêm-se válidos. É por isso que guardar `Client*` e `Channel*` é seguro **enquanto** esses objetos existirem no mapa.
- **Ponteiros penduráveis:** se um `Client` é apagado de `clients` mas continua em `members` de um canal, o `Client*` fica inválido. Por isso `removeClientFromServer` retira o cliente de todos os canais **antes** de `clients.erase`.

### Strings e streams
`std::string` para texto; `std::stringstream` para separar listas por vírgula (`getline(ss, nome, ',')`) e converter números (`ft_atoi`); `std::ostringstream` para montar os numeric replies.

### Exceções
`throw`/`try`/`catch`. Usadas para erros fatais de arranque (`Server::init`: `runtime_error`), para o parser (`Message::ParserError`) e para regras de canal (`Channel::addMember` lança ao exceder o limite ou sem convite; `setTopic` lança quando falta privilégio). `handleJoin`/`handleTopic` apanham e traduzem em numeric replies.

### Enums e *bitmasks*
- `NumericReplies` é um `enum` com os códigos IRC.
- O estado de registo de um `Client` é uma **máscara de bits**: cada passo (PASS, NICK, USER, REAL_NAME) liga um bit com `|=`; `isRegistered` compara com a soma dos 4. O mesmo para os modos do `Channel` (`T=1, K=2, O=4, L=8, I=16`): `toggleMode` liga com `|=` e desliga com `&= ~bit`.

### Membros `static`
`Server::reciveSignal` e `Server::signalHandler` são estáticos porque o *signal handler* é uma função C que não recebe `this`.

### `typedef` e classes aninhadas
`Params`, `Server::client_iterator`, `Channel::iterator` encurtam tipos longos. `Message::ParserError` é uma classe de exceção aninhada.

### Includes e *guards*
Cada `.hpp` tem `#ifndef X_HPP / #define X_HPP / #endif` para não ser incluído duas vezes. Os includes usam caminhos relativos (`"../Utils/Utils.hpp"`).

### Flags do compilador
- `-Wall -Wextra`: ativam avisos.
- `-Werror`: avisos viram erros (obrigatório no ft_irc).
- `-std=c++98`: norma da linguagem exigida.

---

## 8. Estrutura de dados do projeto

### Quem guarda o quê
```text
Server
 ├─ clients  : map<fd, Client>       ← dono dos objetos Client
 ├─ channels : map<nome, Channel>    ← dono dos objetos Channel
 ├─ pollFds  : vector<pollfd>        ← o que o poll() observa
 └─ modos de canal (duplicados)      ← channelKeys, channelLimits, topicRestricted, inviteOnly

Channel
 ├─ members, operators, invites : set<Client*>   ← referências, não donos
 └─ topic, password, limite, bits de modo

Client
 ├─ buffers de entrada e de saída
 ├─ identidade (nick, user, host, realname) + máscara de registo
 └─ my_channels, inbox : set<Channel*>          ← referências, não donos
```

### Referências cruzadas
Canais conhecem clientes **e** clientes conhecem canais. Ao apagar qualquer um, é preciso desfazer os dois lados (`removeClientFromServer`, `eraseChannel`, `Channel::clearInviteList`, `clearMemberAndOperatorsList`). É a zona mais delicada do código.

### Estado duplicado
Os modos `i`, `t`, `k`, `l` existem no `Channel` (bits, chave, limite) **e** no `Server` (`inviteOnly`, `topicRestricted`, `channelKeys`, `channelLimits`). Na prática: a **chave** é validada no `JOIN` com `channelKeys`; o **limite**, o **convite** e a **restrição do tópico** são aplicados pelos bits do `Channel`; `inviteOnly`, `topicRestricted` e `channelLimits` servem sobretudo para **mostrar** os modos em `MODE #canal` (`channelModes`). Têm de ser atualizados em conjunto (ver *Pontos de atenção* no MANUAL.md).

### Ciclo de vida
```text
Cliente: accept → Client criado → registo → comandos → QUIT/RST/recv==0 → disconnectClient
Canal:   1.º JOIN → Channel criado → ... → último membro sai → eraseChannel
```

---

## 9. Build

### Makefile
Descreve **como** compilar. Conceitos usados:
- **Alvos** (`all`, `bonus`, `clean`, `fclean`, `re`) e **dependências** (um alvo só é refeito se as dependências mudaram).
- **Regra de padrão** `obj/%.o: %.cpp`: como compilar qualquer `.cpp` num `.o`, em `obj/`.
- **Variáveis**: `CXX`, `CXXFLAGS`, `SRCS`, `OBJS`; `$(SRCS:.cpp=.o)` troca extensões; `addprefix` acrescenta `obj/`.
- **Variáveis automáticas**: `$<` (fonte), `$@` (alvo), `$(dir $@)` (pasta do alvo).
- **`.PHONY`**: alvos que não são ficheiros.
- **Dependência de headers**: `$(OBJS): $(HEADERS)` recompila quando um `.hpp` muda.

### Compilar e ligar
1. **Compilar**: cada `.cpp` vira um `.o` (código objeto).
2. **Ligar (*link*)**: os `.o` juntam-se no executável. `Utils.o` é partilhado por `ircserv` e `ircbot`.

### `make` vs `make bonus`
`make` gera só o `ircserv`. `make bonus` gera `ircserv` e `ircbot`. `make re` = `fclean` + `all`.

---

## 10. Depuração e testes

| Ferramenta | Para quê |
|---|---|
| `nc -C host porta` | Cliente de texto: escrever IRC à mão. `-C` envia CRLF. |
| Clientes reais (`irssi`, `hexchat`) | Verificar compatibilidade real. |
| `valgrind --leak-check=full --track-fds=yes` | Detetar leaks de memória, acessos inválidos e fds abertos. |
| Scripts em Python (sockets) | Casos automáticos: várias ligações, input hostil, carga. |
| `ss -ltnp` | Ver que processo ocupa uma porta (`Address already in use`). |

Conceitos úteis:
- **Leak de memória**: memória alocada e nunca libertada.
- **Leak de fd**: socket aberto e nunca fechado.
- **Condição de corrida**: não se aplica aqui, porque o servidor tem uma só thread.
- **Pipelining**: enviar vários comandos sem esperar pelas respostas.
- **RST**: fecho abrupto de uma ligação TCP (sem despedida normal).

---

## 11. Glossário

| Termo | Significado |
|---|---|
| **Backlog** | Fila de ligações pendentes antes do `accept`. |
| **Bind** | Associar um socket a um endereço e porta. |
| **Bitmask** | Inteiro em que cada bit representa uma flag. |
| **Broadcast / difusão** | Enviar a todos os membros de um canal. |
| **Buffer** | Zona de memória temporária para dados recebidos ou por enviar. |
| **CRLF** | `\r\n`, fim de linha do IRC. |
| **Event loop** | Ciclo que espera eventos (`poll`) e os trata. |
| **fd** | File descriptor: inteiro que identifica um socket/ficheiro aberto. |
| **Handler** | Função que trata um evento (`handleJoin`, `signalHandler`). |
| **Host** | Máquina/endereço do cliente no prefixo `nick!user@host`. |
| **Loopback** | `127.0.0.1`, a própria máquina. |
| **Multiplexing** | Vigiar muitos fds com uma só chamada (`poll`). |
| **Nick** | Alcunha única de um utilizador. |
| **Numeric reply** | Resposta do servidor com código de 3 dígitos. |
| **Operador** | Utilizador com privilégios num canal. |
| **Parser** | Código que transforma texto em estrutura (comando + parâmetros). |
| **Prefixo** | `:nick!user@host` no início de uma mensagem retransmitida. |
| **RAII** | Recurso preso ao tempo de vida de um objeto. |
| **Registo** | Fase inicial `PASS`+`NICK`+`USER` antes de usar o servidor. |
| **RFC** | Documento que especifica um protocolo (1459 e 2812 para IRC). |
| **Socket** | Ponto de comunicação de rede. |
| **Trailing** | Último parâmetro de uma mensagem IRC, começado por `:`. |
| **Unix signal** | Notificação assíncrona ao processo (`SIGINT`…). |
