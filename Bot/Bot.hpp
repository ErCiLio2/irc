/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.hpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: eteixeir <eteixeir@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/10/27 10:54:16 by eteixeir          #+#    #+#             */
/*   Updated: 2026/12/04 10:42:05 by eteixeir         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#ifndef BOT_HP
# define BOT_HP
# include <sstream>
# include <arpa/inet.h>
# include <iostream>
# include <netinet/in.h>
# include <stdexcept>
# include <stdlib.h>
# include <string>
# include <sys/socket.h>
# include <unistd.h>
# include <ctime>

class Bot
{
  private:
	std::string password;
	int port;
	int fd;
	void sendLine(const std::string &line);
	void handleLine(const std::string &line);
	
  public:
	Bot(std::string password, int port);
	~Bot();
	void init();
	void run();
};
#endif
