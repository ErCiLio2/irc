/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.cpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: eteixeir <eteixeir@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/10/27 11:00:32 by eteixeir          #+#    #+#             */
/*   Updated: 2026/12/08 21:32:27 by eteixeir         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Bot.hpp"

Bot::Bot(std::string password, int port) : password(password), port(port), fd(-1)
{
}

Bot::~Bot()
{
	if (fd != -1)
		close(fd);
}

void Bot::init()
{
	struct sockaddr_in	in;

	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		throw std::runtime_error("Error creating socket");
	in.sin_family = AF_INET;
	in.sin_port = htons(port);
	in.sin_addr.s_addr = inet_addr("127.0.0.1");
	if (connect(fd, (struct sockaddr *)&in, sizeof(in)) < 0)
		throw std::runtime_error("Error connecting to server");
	std::string auth = "PASS " + password + "\r\n"
		+ "NICK bot\r\n"
		+ "USER bot 0 * :bot\r\n"
		+ "JOIN #bot\r\n";
	send(fd, auth.c_str(), auth.size(), 0);
}

void Bot::sendLine(const std::string &line)
{
	std::string out = line + "\r\n";
	send(fd, out.c_str(), out.size(), 0);
}

void Bot::handleLine(const std::string &line)
{
	if (line.find(" 464 ") != std::string::npos)
		throw std::runtime_error("Password incorrect");
	if (line.compare(0, 5, "PING ") == 0)
	{
		sendLine("PONG " + line.substr(5));
		return ;
	}
	if (line.empty() || line[0] != ':')
		return ;

	size_t bang = line.find('!');
	size_t sp = line.find(' ');
	if (bang == std::string::npos || sp == std::string::npos || bang > sp)
		return ;
	std::string nick = line.substr(1, bang - 1);
	std::istringstream iss(line.substr(sp + 1));
	std::string cmd, target;
	iss >> cmd >> target;

	if (cmd == "JOIN" && nick != "bot")
	{
		std::string chan = target.empty() || target[0] != ':' ? target : target.substr(1);
		sendLine("PRIVMSG " + chan + " :Bem-vindo, " + nick + "! Escreve !help para ver os comandos.");
		return ;
	}
	if (cmd != "PRIVMSG")
		return ;
	size_t colon = line.find(" :", sp);
	if (colon == std::string::npos)
		return ;
	std::string text = line.substr(colon + 2);
	std::string dest = (!target.empty() && target[0] == '#') ? target : nick;

	if (text == "!ping")
		sendLine("PRIVMSG " + dest + " :Pong!");
	else if (text == "!help")
		sendLine("PRIVMSG " + dest + " :Comandos: !ping, !help, !time, !hello, !echo <texto>");
	else if (text == "!hello")
		sendLine("PRIVMSG " + dest + " :Ola, " + nick + "!");
	else if (text == "!time")
	{
		char buf[64];
		time_t now = time(NULL);
		strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", localtime(&now));
		sendLine("PRIVMSG " + dest + " :Hora do servidor: " + buf);
	}
	else if (text.compare(0, 6, "!echo ") == 0 && text.size() > 6)
		sendLine("PRIVMSG " + dest + " :" + text.substr(6));
	else if (text.compare(0, 1, "!") == 0)
		sendLine("PRIVMSG " + dest + " :Comando desconhecido. Usa !help.");
}

void Bot::run()
{
	char		buf[1024];
	std::string pending;

	while (true)
	{
		int n = recv(fd, buf, sizeof(buf) - 1, 0);
		if (n <= 0)
			break ;
		pending.append(buf, n);
		size_t pos;
		while ((pos = pending.find('\n')) != std::string::npos)
		{
			std::string line = pending.substr(0, pos);
			pending.erase(0, pos + 1);
			if (!line.empty() && line[line.size() - 1] == '\r')
				line.erase(line.size() - 1);
			handleLine(line);
		}
	}
	std::cerr << "Connection closed by server" << std::endl;
}
