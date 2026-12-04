/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   utils.cpp                                          :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: eteixeir <eteixeir@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/04 08:55:36 by mmuzembe          #+#    #+#             */
/*   Updated: 2026/12/04 10:33:01 by eteixeir         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../inc/Bot.hpp"
#include "../inc/Utils.hpp"

int ft_atoi(const char *str) {
	std::stringstream ss;
	ss << str;
	int val;
	ss >> val;
	if (!ss.eof() || ss.fail() || ss.bad())
		return (-1);
	return (val);
}

bool equalsIgnoreCase(const std::string& s1, const std::string& s2) {
    if (s1.length() != s2.length()) return false;
    
    for (size_t i = 0; i < s1.length(); ++i) {
        if (::tolower(static_cast<unsigned char>(s1[i])) != ::tolower(static_cast<unsigned char>(s2[i]))) {
            return false;
        }
    }
    return true;
}

static inline void	nonBlocking(int socket)
{
	if (fcntl(socket, F_SETFL, O_NONBLOCK) < 0)
		throw std::runtime_error(std::string("fcntl failure: ") + strerror(errno));
}

static std::string toUpper(std::string str)
{
	for (size_t i = 0; i < str.size(); i++)
		str[i] = std::toupper(static_cast<unsigned char>(str[i]));
	return (str);
}

static bool isEmptyText(const std::string &str)
{
	if (str.empty())
		return (true);
	if (str == "\n" || str == "\r\n")
		return (true);
	return (false);
} 

static bool isSpecialChar(char c)
{
	if (c == '[' || c == ']' || c == '\\' || c == '`')
		return (true);
	if (c == '_' || c == '^' || c == '{' || c == '|' || c == '}')
		return (true);
	return (false);
}

static bool isValidNick(const std::string &nick)
{
	if (nick.empty() || nick.size() > 30)
		return (false);
	unsigned char first = static_cast<unsigned char>(nick[0]);
	if (!std::isalpha(first) && !isSpecialChar(nick[0]))
		return (false);
	for (size_t i = 1; i < nick.size(); i++)
	{
		unsigned char ch = static_cast<unsigned char>(nick[i]);
		if (!std::isalnum(ch) && !isSpecialChar(nick[i]) && nick[i] != '-')
			return (false);
	}
	return (true);
}
