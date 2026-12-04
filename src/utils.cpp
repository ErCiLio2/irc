/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   utils.cpp                                          :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: mmuzembe <manuelmuzembela08@student.42.fr  +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/04 08:55:36 by mmuzembe          #+#    #+#             */
/*   Updated: 2026/12/04 08:56:11 by mmuzembe         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../inc/Bot.hpp"

int ft_atoi(const char *str) {
	std::stringstream ss;
	ss << str;
	int val;
	ss >> val;
	if (!ss.eof() || ss.fail() || ss.bad())
		return (-1);
	return (val);
}