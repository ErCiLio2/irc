#ifndef UTILS_HPP
#define UTILS_HPP
# include "Replies.hpp"
# include <string>

static inline void	nonBlocking(int socket);
static std::string toUpper(std::string str);
static bool isEmptyText(const std::string &str);
static bool isSpecialChar(char c);
static bool isValidNick(const std::string &nick);
static inline struct pollfd	addNewSocket(int socket);

#endif