#ifndef UTILS_HPP
#define UTILS_HPP
# include <string>
# include "Replies.hpp"

int     ft_atoi(const char *str);
void	nonBlocking(int socket);
std::string toUpper(std::string str);
bool    isEmptyText(const std::string &str);
bool    isSpecialChar(char c);
bool    isValidNick(const std::string &nick);
bool    equalsIgnoreCase(const std::string& s1, const std::string& s2);
#endif