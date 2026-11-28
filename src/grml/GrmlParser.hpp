// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <sstream>
#include <algorithm>
#include <regex>
#include "GrmlEnvironment.hpp"

namespace grml
{
	struct NetworkTemplate
	{
		std::string name;
		std::vector<std::string> params;
		std::vector<std::string> bodyLines;
	};

	class Parser
	{
	public:
		static bool parse(const std::string& source, Program& prog, std::string& errorOut)
		{
			prog.clear();
			prog.rawSource = source;
			std::unordered_map<std::string, NetworkTemplate> networkTemplates;
			std::unordered_map<std::string, bool> hasExplicitWidget;

			std::istringstream stream(source);
			std::vector<std::string> allLines;
			std::string line;
			while (std::getline(stream, line))
				allLines.push_back(line);

			return processLines(allLines, prog, networkTemplates, hasExplicitWidget, 0, errorOut);
		}

	private:
		static std::string trim(const std::string& s)
		{
			auto wsfront = std::find_if_not(s.begin(), s.end(), [](int c)
				{ return std::isspace(c); });
			auto wsback = std::find_if_not(s.rbegin(), s.rend(), [](int c)
				{ return std::isspace(c); })
				.base();
			return (wsback <= wsfront ? std::string() : std::string(wsfront, wsback));
		}

		static std::string replaceAll(std::string str, const std::string& from, const std::string& to)
		{
			size_t start_pos = 0;
			while ((start_pos = str.find(from, start_pos)) != std::string::npos)
			{
				str.replace(start_pos, from.length(), to);
				start_pos += to.length();
			}
			return str;
		}

		static bool processLines(const std::vector<std::string>& lines,
			Program& prog,
			std::unordered_map<std::string, NetworkTemplate>& templates,
			std::unordered_map<std::string, bool>& hasWidget,
			int depth,
			std::string& errorOut)
		{
			if (depth > 16)
			{
				errorOut = "Recursion too deep in 'call' invocations";
				return false;
			}

			bool inNetwork = false;
			std::string currentNetName;

			for (size_t i = 0; i < lines.size(); ++i)
			{
				std::string line = lines[i];
				auto commentPos = line.find('#');
				if (commentPos != std::string::npos)
					line = line.substr(0, commentPos);

				line = trim(line);
				if (line.empty())
					continue;

				std::istringstream lineStream(line);
				std::string token;
				lineStream >> token;

				if (token == "network" || token == "net")
				{
					inNetwork = true;
					auto openParen = line.find('(');
					auto closeParen = line.find(')');
					if (openParen != std::string::npos && closeParen != std::string::npos)
					{
						currentNetName = trim(line.substr(token.length(), openParen - token.length()));
						std::string paramStr = line.substr(openParen + 1, closeParen - openParen - 1);
						std::istringstream pStream(paramStr);
						std::string p;
						NetworkTemplate tmpl;
						tmpl.name = currentNetName;
						while (std::getline(pStream, p, ','))
							tmpl.params.push_back(trim(p));
						templates[currentNetName] = tmpl;
					}
					continue;
				}

				if (inNetwork)
				{
					if (token == "end")
					{
						inNetwork = false;
					}
					else
					{
						templates[currentNetName].bodyLines.push_back(line);
					}
					continue;
				}

				if (token == "call" || token == "cl")
				{
					auto openParen = line.find('(');
					auto closeParen = line.find(')');
					if (openParen != std::string::npos && closeParen != std::string::npos)
					{
						std::string netName = trim(line.substr(token.length(), openParen - token.length()));
						if (templates.find(netName) == templates.end())
						{
							errorOut = "Network model not found: " + netName;
							return false;
						}

						std::string argsStr = line.substr(openParen + 1, closeParen - openParen - 1);
						std::unordered_map<std::string, std::string> args;
						std::istringstream aStream(argsStr);
						std::string pair;
						while (std::getline(aStream, pair, ','))
						{
							auto eq = pair.find('=');
							if (eq != std::string::npos)
								args[trim(pair.substr(0, eq))] = trim(pair.substr(eq + 1));
						}

						const auto& tmpl = templates[netName];
						std::vector<std::string> expandedLines;
						for (const auto& bLine : tmpl.bodyLines)
						{
							std::string exp = bLine;
							for (const auto& arg : args)
							{
								exp = replaceAll(exp, "{" + arg.first + "}", arg.second);
							}
							expandedLines.push_back(exp);
						}

						if (!processLines(expandedLines, prog, templates, hasWidget, depth + 1, errorOut))
							return false;
					}
					continue;
				}

				if (token == "node" || token == "input" || token == "var")
					parseNode(line, prog);
				else if (token == "output")
					parseOutput(line, prog);
				else if (token == "rail")
					parseRail(line, prog);
				else if (token == "set")
					parseSet(line, prog);
				else if (token == "relate" || token == "rel")
					parseRelate(line, prog);
				else if (token == "observe" || token == "obs")
					parseObserve(line, prog);
				else if (token == "widget")
					parseWidget(line, prog, hasWidget);
			}

			if (prog.nodes.find("out") != prog.nodes.end() &&
				std::find(prog.outputs.begin(), prog.outputs.end(), "out") == prog.outputs.end())
			{
				prog.outputs.push_back("out");
			}
			if (prog.nodes.find("out_r") != prog.nodes.end() &&
				std::find(prog.outputs.begin(), prog.outputs.end(), "out_r") == prog.outputs.end())
			{
				prog.outputs.push_back("out_r");
			}

			return true;
		}

		static void parseNode(const std::string& line, Program& prog)
		{
			std::smatch match;
			std::regex re(R"((node|input|var)\s+([a-zA-Z0-9_]+)(\s*=\s*([-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?))?)");
			if (std::regex_search(line, match, re))
			{
				NodeInfo n;
				n.name = match[2];
				std::string kindStr = match[1];
				if (kindStr == "input")
					n.kind = NodeKind::Input;
				else if (kindStr == "var")
					n.kind = NodeKind::Var;
				else
					n.kind = NodeKind::Standard;

				if (match[3].matched)
					n.initialValue = std::stod(match[4]);

				n.isSigned = (line.find("signed") != std::string::npos);
				n.isFixed = (line.find("fixed") != std::string::npos);
				prog.nodes[n.name] = n;
			}
		}

		static void parseOutput(const std::string& line, Program& prog)
		{
			std::smatch match;
			std::regex re(R"(output\s+([a-zA-Z0-9_]+))");
			if (std::regex_search(line, match, re))
			{
				std::string name = match[1];
				prog.outputs.push_back(name);
				if (prog.nodes.find(name) == prog.nodes.end())
				{
					NodeInfo n;
					n.name = name;
					n.kind = NodeKind::Output;
					n.isSigned = true;
					prog.nodes[name] = n;
				}
			}
		}

		static void parseRail(const std::string& line, Program& prog)
		{
			std::smatch match;
			std::regex re(R"(rail\s+([a-zA-Z0-9_]+)\s+([0-9\.]+))");
			if (std::regex_search(line, match, re))
				prog.rails[match[1]] = std::stod(match[2]);
		}

		static void parseSet(const std::string& line, Program& prog)
		{
			auto eq = line.find('=');
			if (eq != std::string::npos)
			{
				std::string left = trim(line.substr(3, eq - 3));
				std::string right = trim(line.substr(eq + 1));

				auto whenPos = right.find("when");
				if (whenPos != std::string::npos)
					right = trim(right.substr(0, whenPos));

				Assignment assign;
				assign.targetNode = left;
				assign.expression = ExpressionCompiler::compile(right);
				prog.compiledStateUpdates.push_back(assign);
			}
		}

		static void parseRelate(const std::string& line, Program& prog)
		{
			auto colon = line.find(':');
			auto eq = line.find('=');
			if (colon != std::string::npos && eq != std::string::npos && eq > colon)
			{
				std::string target = trim(line.substr(colon + 1, eq - colon - 1));
				std::string expr = trim(line.substr(eq + 1));

				auto pmPos = expr.find("±");
				if (pmPos == std::string::npos)
					pmPos = expr.find("+/-");
				if (pmPos != std::string::npos)
					expr = trim(expr.substr(0, pmPos));

				auto whenPos = expr.find("when");
				if (whenPos != std::string::npos)
					expr = trim(expr.substr(0, whenPos));

				Assignment assign;
				assign.targetNode = target;
				assign.expression = ExpressionCompiler::compile(expr);
				prog.compiledRelations.push_back(assign);

				if (prog.nodes.find(target) == prog.nodes.end())
				{
					NodeInfo n;
					n.name = target;
					n.isSigned = true;
					prog.nodes[target] = n;
				}
			}
		}

		static void parseObserve(const std::string& line, Program& prog)
		{
			std::smatch match;
			std::regex re(R"(observe\s+([a-zA-Z0-9_]+)\s*=\s*([-+]?[0-9]*\.?[0-9]+))");
			if (std::regex_search(line, match, re))
				prog.observations[match[1]] = std::stod(match[2]);
		}

		static void parseWidget(const std::string& line, Program& prog, std::unordered_map<std::string, bool>& hasWidget)
		{
			std::smatch match;
			std::regex re(R"(widget\s+([a-zA-Z0-9_]+)\s*:\s*([a-zA-Z0-9_]+)\((.*)\))");
			if (std::regex_search(line, match, re))
			{
				WidgetBinding w;
				w.id = match[1];
				std::string typeStr = match[2];
				std::string argsStr = match[3];

				if (typeStr == "labeled_slider" || typeStr == "slider")
					w.type = WidgetType::Slider;
				else if (typeStr == "knob" || typeStr == "knobs4")
					w.type = WidgetType::Knob;
				else if (typeStr == "on_off" || typeStr == "toggle")
					w.type = WidgetType::Toggle;
				else if (typeStr == "mode" || typeStr == "choice")
					w.type = WidgetType::Choice;
				else
					w.type = WidgetType::Slider;

				std::istringstream iss(argsStr);
				std::string pair;
				while (std::getline(iss, pair, ','))
				{
					pair = trim(pair);
					auto eq = pair.find('=');
					if (eq != std::string::npos)
					{
						std::string k = trim(pair.substr(0, eq));
						std::string v = trim(pair.substr(eq + 1));

						if (!v.empty() && v.front() == '"' && v.back() == '"')
							v = v.substr(1, v.size() - 2);

						if (k == "node")
						{
							w.targetNode = v;
							hasWidget[v] = true;
							if (prog.nodes.find(v) != prog.nodes.end())
							{
								w.defaultValue = static_cast<float>(prog.nodes[v].initialValue);
							}
						}
						else if (k == "label")
							w.label = v;
						else if (k == "lo")
							w.min = std::stof(v);
						else if (k == "hi")
							w.max = std::stof(v);
						else if (k == "def" || k == "default")
						{
							w.defaultValue = std::stof(v);
							if (prog.nodes.find(w.targetNode) != prog.nodes.end())
							{
								prog.nodes[w.targetNode].initialValue = w.defaultValue;
							}
						}
						else if (k == "options")
						{
							std::istringstream optStream(v);
							std::string opt;
							while (std::getline(optStream, opt, '|'))
								w.options.push_back(trim(opt));
						}
					}
				}

				if (w.label.empty())
					w.label = w.targetNode.empty() ? w.id : w.targetNode;

				prog.widgets.push_back(w);
			}
		}
	};
} // namespace grml