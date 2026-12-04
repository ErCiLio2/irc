# **************************************************************************** #
#                                                                              #
#                                                         :::      ::::::::    #
#    Makefile                                           :+:      :+:    :+:    #
#                                                     +:+ +:+         +:+      #
#    By: eteixeir <eteixeir@student.42.fr>          +#+  +:+       +#+         #
#                                                 +#+#+#+#+#+   +#+            #
#    Created: 2026/10/12 13:35:33 by eteixeir          #+#    #+#              #
#    Updated: 2026/12/04 10:58:43 by eteixeir         ###   ########.fr        #
#                                                                              #
# **************************************************************************** #

NAME=ircserv
NAME_BOT=ircbot

SRCS_CLIENT = _src/Client.cpp
HEADER_CLIENT = _inc/Client.hpp

SRCS_CHANNEL = _src/Channel.cpp
HEADER_CHANNEL = _inc/Channel.hpp

SRCS_PARSER = _src/Message.cpp
HEADER_PARSER = _inc/Message.hpp

SRCS_UTILS = _src/Replies.cpp
HEADER_UTILS = _inc/Replies.hpp

SRCS_SERVER = _src/Server.cpp
HEADER_SERVER = _inc/Server.hpp

SRCS_BOT = _src/Bot.cpp
HEADER_BOT = _inc/Bot.hpp

INCLUDES = $(addprefix -I , Utils Server Parser Channel Client Bot)

SRCS= _src/main.cpp _src/utils.cpp $(SRCS_SERVER) $(SRCS_CLIENT) $(SRCS_PARSER) $(SRCS_CHANNEL) $(SRCS_UTILS)
OBJS= $(SRCS:.cpp=.o)
OBJS_BOT= $(SRCS_BOT:.cpp=.o)
CXX= c++

CXXFLAGS = -std=c++98 -Wall -Wextra -Werror  $(INCLUDES)

all: $(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(NAME) $(OBJS)

bonus: $(NAME) $(NAME_BOT)

$(NAME_BOT): $(OBJS_BOT)
	$(CXX) $(CXXFLAGS) -o $(NAME_BOT) $(OBJS_BOT)

$(OBJS): $(HEADER_CHANNEL) $(HEADER_CLIENT) $(HEADER_PARSER) $(HEADER_SERVER) $(HEADER_UTILS)

$(OBJS_BOT): $(HEADER_BOT)

clean:
	rm -f $(OBJS) $(OBJS_BOT)

fclean: clean
	rm -fr $(NAME) $(NAME_BOT)

re: fclean all

.PHONY: all bonus clean fclean re
