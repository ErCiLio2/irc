# **************************************************************************** #
#                                                                              #
#                                                         :::      ::::::::    #
#    Makefile                                           :+:      :+:    :+:    #
#                                                     +:+ +:+         +:+      #
#    By: eteixeir <eteixeir@student.42.fr>          +#+  +:+       +#+         #
#                                                 +#+#+#+#+#+   +#+            #
#    Created: 2026/10/12 13:35:33 by eteixeir          #+#    #+#              #
#    Updated: 2026/12/08 22:09:29 by eteixeir         ###   ########.fr        #
#                                                                              #
# **************************************************************************** #

NAME=ircserv
HEADERS = Server/Client/Client.hpp\
	Server/Channel/Channel.hpp\
	Server/Message/Message.hpp\
	Server/Server.hpp
SRCS = Server/main.cpp\
	Utils/Utils.cpp\
	Server/Channel/Channel.cpp\
	Server/Client/Client.cpp\
	Server/Message/Message.cpp\
	Server/Server.cpp
OBJ_DIR = obj
OBJS= $(addprefix $(OBJ_DIR)/, $(SRCS:.cpp=.o))

NAME_BOT=ircbot
SRCS_BOT = Bot/Bot.cpp\
	Bot/main.cpp\
	Utils/Utils.cpp
HEADER_BOT = Bot/Bot.hpp\
	Utils/Utils.hpp
OBJS_BOT= $(addprefix $(OBJ_DIR)/, $(SRCS_BOT:.cpp=.o))

INCLUDES = $(addprefix -I , Utils Server Parser Channel Client Bot)
CXX= c++
CXXFLAGS = -std=c++98 -Wall -Wextra -Werror

all: $(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(NAME) $(OBJS)

bonus: $(NAME) $(NAME_BOT)

$(NAME_BOT): $(OBJS_BOT)
	$(CXX) $(CXXFLAGS) -o $(NAME_BOT) $(OBJS_BOT)

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJS): $(HEADERS)

$(OBJS_BOT): $(HEADER_BOT)


clean:
	rm -rf $(OBJ_DIR)

fclean: clean
	rm -fr $(NAME) $(NAME_BOT)

re: fclean all

.PHONY: all bonus clean fclean re
