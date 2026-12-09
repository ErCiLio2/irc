# Guia de testes — ft_irc

Guia dos testes feitos ao servidor (`ircserv`) e ao bot (`ircbot`). Cada secção diz **o que se testa**, **como** e **o que deve acontecer**. Todos os testes foram corridos com sucesso na versão atual.

## 0. Preparação

```bash
make re bonus                 # compila ircserv e ircbot
./ircserv 6667 pw             # terminal 1
nc -C localhost 6667          # terminal 2, 3, ... (um por cliente)
```

`-C` faz o `nc` enviar `\r\n`. Sem ele, só `\n` chega ao servidor (também é aceite, ver 7).

Registo de um cliente (colar no `nc`):

```text
PASS pw
NICK alice
USER alice 0 * :Alice
```

Os exemplos abaixo assumem dois clientes registados: `alice` e `bob`.

## 1. Registo e ligação

| Teste | Enviar | Esperado |
|---|---|---|
| Registo correto | `PASS pw`, `NICK alice`, `USER alice 0 * :A` | `001` a `004` (welcome) |
| Password errada | `PASS errada` + `NICK`/`USER` | `464 Password incorrect` |
| Comando sem registo | `JOIN #a` antes de registar | erro `451` (não registado) |
| Sem `PASS` | só `NICK` e `USER` | não recebe `001` |
| `PASS` no fim | `NICK`, `USER`, depois `PASS pw` | regista (`001`) |
| Nick duplicado | segundo cliente com `NICK alice` | `433` |
| Nick inválido | `NICK #mau` | `432` |
| `PASS`/`USER` repetidos | depois de registado | `462` |
| `PING` | `PING x` | `PONG ... :x` |
| `QUIT` | `QUIT :adeus` | o canal vê `QUIT ... adeus` e o socket fecha |

## 2. Parâmetros em falta e comandos inválidos

Enviar o comando sem argumentos e verificar o código:

| Comando | Código |
|---|---|
| `JOIN`, `PART`, `KICK`, `INVITE`, `MODE`, `TOPIC` | `461` (parâmetros insuficientes) |
| `PRIVMSG` | `411` (sem destinatário) |
| `PRIVMSG alice` | `412` (sem texto) |
| `NICK` | `431` |
| `FOOBAR` | `421` (comando desconhecido) |

Os comandos são case-insensitive: `privmsg alice :oi` funciona.

## 3. Canais e mensagens

| Teste | Enviar | Esperado |
|---|---|---|
| Criar canal | `JOIN #g` | eco do `JOIN`, `353` com `@alice`, `366`; quem cria é operador |
| Entrar | `bob`: `JOIN #g` | alice vê o `JOIN` de bob |
| Mensagem a canal | `PRIVMSG #g :ola` | bob recebe |
| Mensagem privada | `PRIVMSG alice :oi` | alice recebe |
| `NOTICE` | `NOTICE #g :aviso` | os outros recebem; sem erros de volta |
| Destino inexistente | `PRIVMSG nobody :x` | `401` |
| Canal inexistente | `PRIVMSG #nao :x` | erro `40x` |
| Sair | `PART #g` | `PART` para todos; canal vazio é apagado |
| `PART` em canal inexistente | `PART #nao` | `403` |
| Lista de canais | `JOIN #a,#b` / `PART #a,#b` | entra/sai de ambos |
| Chaves por canal | `JOIN #a,#b ka,kb` | cada chave associada ao canal respetivo |
| Vários destinos | `PRIVMSG bob,#a,#b :multi` | entregue a todos |
| `NAMES #g` | | `353` + `366` |
| `NAMES` | | `353` dos seus canais + `366 *` |
| `NAMES #zz` | canal inexistente | só `366` |
| Mudar nick | `NICK alice2` | os outros veem `NICK` |

## 4. Operadores e modos

Com `alice` operadora e `bob` membro de `#g`:

| Teste | Enviar | Esperado |
|---|---|---|
| `TOPIC` definir | `alice`: `TOPIC #g :novo` | todos veem `TOPIC` |
| `TOPIC` consultar | `bob`: `TOPIC #g` | `332` com o tópico |
| `+t` | `MODE #g +t`; `bob`: `TOPIC #g :x` | `482` (não é operador) |
| `+o` | `MODE #g +o bob`; bob muda o tópico | `+o bob` difundido; bob já pode |
| `-o` | `MODE #g -o bob` | bob volta a ser membro normal |
| `MODE` por não-operador | `bob`: `MODE #g +i` | `482` |
| Consultar modos | `MODE #g` | `324` |
| Modo desconhecido | `MODE #g +x` | `472` |
| `+l` inválido | `MODE #g +l abc` | não crasha |
| `+k` | `MODE #g +k sec`; terceiro cliente `JOIN #g` | `475`; com `JOIN #g sec` entra |
| `+l` | `MODE #g +l 2`; terceiro `JOIN #g` | `471` (canal cheio) |
| `+i` | `MODE #g +i`; terceiro `JOIN #g` | `473` |
| `INVITE` | `alice`: `INVITE eve #g` | `341`; eve já consegue entrar |
| `INVITE` inválido | nick inexistente / já membro | `401` / `443` |
| `KICK` | `alice`: `KICK #g eve :bye` | eve recebe `KICK`; sai do canal |
| `KICK` por não-operador | `bob`: `KICK #g eve` | `482` |
| `KICK` inexistente | `KICK #g nobody` | `441` |

## 5. Robustez (input hostil)

Feitos com um script em Python (sockets). Em todos o servidor tem de continuar a responder a novos clientes:

- **Linhas vazias** e só espaços ou `:`.
- **Linha de 10 KB** num `PRIVMSG`.
- **Bytes binários** (`\x00`, `\xff`) no texto.
- **LF sem CR** (`JOIN #x\n`).
- **Mensagem partida em dois pacotes** (`JOIN ` e depois `#pp\r\n`): tem de ser montada.
- **Várias mensagens no mesmo pacote** (`PING a\r\nPING b\r\n`): respondidas ambas.
- **100 KB sem CRLF**: o buffer não pode rebentar.
- **Desconexão abrupta** (RST com `SO_LINGER`) e ligação fechada a meio de um comando.

## 6. Carga

- **Cliente lento:** um cliente não lê enquanto outro envia 3000 mensagens de 200 bytes para o mesmo canal. O servidor não pode bloquear (testa `sendBuffers` e `POLLOUT`).
- **200 clientes** registados em simultâneo; todos entram em `#big`; uma mensagem chega aos outros 199.

## 7. Arranque e shutdown

| Teste | Esperado |
|---|---|
| `Ctrl+C` (`SIGINT`) e `SIGQUIT` | termina com código 0 |
| Sem argumentos, porta não numérica, `0`, `70000`, `-1`, password vazia, argumentos a mais | erro e código ≠ 0 |
| Porta já ocupada | `bind failure` e código ≠ 0 |

## 8. Memória

```bash
valgrind --leak-check=full --show-leak-kinds=all --track-fds=yes ./ircserv 6667 pw
```

Ligar clientes, usar JOIN/MODE/TOPIC/INVITE/KICK/NICK/PART e terminar com `Ctrl+C`. Resultado: `All heap blocks were freed`, 0 erros e só os 3 descritores standard abertos.

## 9. Bónus: `ircbot`

Com o servidor a correr:

```bash
./ircbot 6667 pw
```

| Teste | Esperado |
|---|---|
| Ligação | o bot regista-se como `bot` e entra em `#bot` |
| `PRIVMSG #bot :!ping` | `bot` responde `Pong!` |
| `PRIVMSG #bot :!help` | `bot` responde `Comandos disponiveis: !ping, !help` |
| `PRIVMSG #bot :!outra` | sem resposta |
| `PRIVMSG bot :!ping` | sem resposta (só responde em `#bot`) |
| Password errada | `Error: Password incorrect`, código 1 |
| Servidor desligado | `Error: Error connecting to server`, código 1 |
| Sem argumentos / porta não numérica | mensagem de uso ou de porta inválida, código 1 |
| `Ctrl+C` no bot | termina |
| Servidor cai com o bot ligado | o bot termina |

## 10. Limitações conhecidas

- O bot só reconhece `!ping` e `!help`, e só no canal `#bot`.
- Não há ficheiros de testes no repositório (`*test*` está no `.gitignore`); os scripts de robustez, carga e bot usados nesta validação estavam fora do repo.
