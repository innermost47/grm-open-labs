// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Anthony Charretier
#pragma once

#include "GrmlDsp.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <stack>
#include <string>
#include <unordered_map>
#include <vector>

namespace grml
{
	enum class NodeKind
	{
		Standard,
		Input,
		Var,
		Output,
		Learn
	};

	struct NodeInfo
	{
		std::string name;
		NodeKind kind = NodeKind::Standard;
		double initialValue = 1.0;
		bool isSigned = false;
		bool isFixed = false;
	};

	enum class WidgetType
	{
		Slider,
		Knob,
		Toggle,
		Choice,
		Label,
		Scope,
		Unknown
	};

	struct WidgetBinding
	{
		std::string id;
		WidgetType type = WidgetType::Slider;
		std::string targetNode;
		std::string label;
		float min = 0.0f;
		float max = 1.0f;
		float defaultValue = 0.0f;
		std::vector<std::string> options;
	};

	enum class OpType
	{
		Value,
		NodeRead,
		Neg,
		Add,
		Sub,
		Mul,
		Div,
		Pow,
		Sin,
		Cos,
		Exp,
		Sqrt,
		Tanh,
		Abs,
		DbToLin,
		SoundSpeed,
		SoftClip,
		RoomL,
		RoomR,
		Pluck,
		HertzStrike,
		BowFriction
	};

	inline dsp::RoomUnit &roomUnitState() noexcept
	{
		static dsp::RoomUnit unit;
		return unit;
	}

	struct ExprNode
	{
		OpType op = OpType::Value;
		double constantValue = 0.0;
		std::string nodeName;
		std::vector<ExprNode> children;

		inline double eval(const std::unordered_map<std::string, double> &env) const noexcept
		{
			switch (op)
			{
			case OpType::Value:
				return constantValue;
			case OpType::NodeRead:
			{
				auto it = env.find(nodeName);
				return (it != env.end()) ? it->second : 0.0;
			}
			case OpType::Neg:
				return -children[0].eval(env);
			case OpType::Add:
				return children[0].eval(env) + children[1].eval(env);
			case OpType::Sub:
				return children[0].eval(env) - children[1].eval(env);
			case OpType::Mul:
				return children[0].eval(env) * children[1].eval(env);
			case OpType::Div:
			{
				const double d = children[1].eval(env);
				return (std::abs(d) > 1e-12) ? (children[0].eval(env) / d) : 0.0;
			}
			case OpType::Pow:
			{
				const double base = children[0].eval(env);
				const double expVal = children[1].eval(env);
				if (base < 0.0 && std::floor(expVal) != expVal)
					return 0.0;
				const double res = std::pow(base, expVal);
				return std::isfinite(res) ? res : 0.0;
			}
			case OpType::Sin:
				return std::sin(children[0].eval(env));
			case OpType::Cos:
				return std::cos(children[0].eval(env));
			case OpType::Exp:
				return std::exp(std::clamp(children[0].eval(env), -50.0, 50.0));
			case OpType::Sqrt:
				return std::sqrt(std::max(0.0, children[0].eval(env)));
			case OpType::Tanh:
				return std::tanh(children[0].eval(env));
			case OpType::Abs:
				return std::abs(children[0].eval(env));
			case OpType::DbToLin:
				return dsp::dbToLinear(children[0].eval(env));
			case OpType::SoundSpeed:
				return dsp::soundSpeed(children[0].eval(env));
			case OpType::SoftClip:
				return dsp::softClip(children[0].eval(env));
			case OpType::RoomL:
			{
				const double sig = children.size() > 0 ? children[0].eval(env) : 0.0;
				const double rSize = children.size() > 1 ? children[1].eval(env) : 8.0;
				const double absCoeff = children.size() > 2 ? children[2].eval(env) : 0.2;
				const double dist = children.size() > 3 ? children[3].eval(env) : 2.0;
				const double tempC = children.size() > 4 ? children[4].eval(env) : 20.0;
				auto &unit = roomUnitState();
				unit.stepStereo(sig, rSize, absCoeff, dist, tempC, unit.sampleRate);
				return unit.outL;
			}
			case OpType::RoomR:
			{
				return roomUnitState().outR;
			}
			case OpType::Pluck:
			case OpType::HertzStrike:
			case OpType::BowFriction:
				return 0.0;
			}
			return 0.0;
		}
	};

	struct Assignment
	{
		std::string targetNode;
		ExprNode expression;
		double railLimit = 0.0;
	};

	struct Program
	{
		std::unordered_map<std::string, NodeInfo> nodes;
		std::vector<Assignment> compiledRelations;
		std::vector<Assignment> compiledStateUpdates;
		std::unordered_map<std::string, double> rails;
		std::unordered_map<std::string, double> observations;
		std::vector<WidgetBinding> widgets;
		std::vector<std::string> outputs;

		std::string outLeftNode = "out";
		std::string outRightNode = "out_r";
		std::string rawSource;

		void clear()
		{
			nodes.clear();
			compiledRelations.clear();
			compiledStateUpdates.clear();
			rails.clear();
			observations.clear();
			widgets.clear();
			outputs.clear();
			outLeftNode = "out";
			outRightNode = "out_r";
			rawSource.clear();
		}
	};

	class ExpressionCompiler
	{
	public:
		static ExprNode compile(const std::string &expressionStr)
		{
			std::vector<Token> tokens = tokenize(expressionStr);
			if (tokens.empty())
				return ExprNode{OpType::Value, 0.0, "", {}};

			std::stack<ExprNode> outputStack;
			std::stack<Token> opStack;

			auto applyOp = [&]()
			{
				if (opStack.empty())
					return;
				Token op = opStack.top();
				opStack.pop();

				if (op.type == TokenType::Function)
				{
					ExprNode fnNode;
					if (op.strVal == "sin")
						fnNode.op = OpType::Sin;
					else if (op.strVal == "cos")
						fnNode.op = OpType::Cos;
					else if (op.strVal == "exp")
						fnNode.op = OpType::Exp;
					else if (op.strVal == "sqrt")
						fnNode.op = OpType::Sqrt;
					else if (op.strVal == "tanh")
						fnNode.op = OpType::Tanh;
					else if (op.strVal == "abs")
						fnNode.op = OpType::Abs;
					else if (op.strVal == "db2lin")
						fnNode.op = OpType::DbToLin;
					else if (op.strVal == "sound_speed")
						fnNode.op = OpType::SoundSpeed;
					else if (op.strVal == "soft_clip")
						fnNode.op = OpType::SoftClip;
					else if (op.strVal == "room_l")
						fnNode.op = OpType::RoomL;
					else if (op.strVal == "room_r")
						fnNode.op = OpType::RoomR;
					else if (op.strVal == "pluck")
						fnNode.op = OpType::Pluck;
					else if (op.strVal == "strike")
						fnNode.op = OpType::HertzStrike;
					else if (op.strVal == "bow")
						fnNode.op = OpType::BowFriction;
					else
						fnNode.op = OpType::Sin;

					const int argCount = op.argCount;
					std::vector<ExprNode> args(argCount);
					for (int k = argCount - 1; k >= 0; --k)
					{
						if (!outputStack.empty())
						{
							args[k] = outputStack.top();
							outputStack.pop();
						}
					}
					fnNode.children = std::move(args);
					outputStack.push(fnNode);
					return;
				}

				if (op.type == TokenType::UnaryMinus)
				{
					if (outputStack.empty())
						return;
					ExprNode operand = outputStack.top();
					outputStack.pop();
					ExprNode node;
					node.op = OpType::Neg;
					node.children.push_back(operand);
					outputStack.push(node);
					return;
				}

				if (outputStack.size() < 2)
					return;
				ExprNode right = outputStack.top();
				outputStack.pop();
				ExprNode left = outputStack.top();
				outputStack.pop();

				ExprNode node;
				switch (op.opChar)
				{
				case '+':
					node.op = OpType::Add;
					break;
				case '-':
					node.op = OpType::Sub;
					break;
				case '*':
					node.op = OpType::Mul;
					break;
				case '/':
					node.op = OpType::Div;
					break;
				case '^':
					node.op = OpType::Pow;
					break;
				default:
					node.op = OpType::Add;
					break;
				}
				node.children.push_back(left);
				node.children.push_back(right);
				outputStack.push(node);
			};

			for (size_t idx = 0; idx < tokens.size(); ++idx)
			{
				const auto &tok = tokens[idx];
				if (tok.type == TokenType::Number)
					outputStack.push(ExprNode{OpType::Value, tok.numVal, "", {}});
				else if (tok.type == TokenType::Identifier)
					outputStack.push(ExprNode{OpType::NodeRead, 0.0, tok.strVal, {}});
				else if (tok.type == TokenType::Function)
					opStack.push(tok);
				else if (tok.type == TokenType::Comma)
				{
					while (!opStack.empty() && opStack.top().type != TokenType::OpenParen)
						applyOp();
				}
				else if (tok.type == TokenType::OpenParen)
					opStack.push(tok);
				else if (tok.type == TokenType::CloseParen)
				{
					while (!opStack.empty() && opStack.top().type != TokenType::OpenParen)
						applyOp();
					if (!opStack.empty())
						opStack.pop();

					if (!opStack.empty() && opStack.top().type == TokenType::Function)
						applyOp();
				}
				else if (tok.type == TokenType::Operator || tok.type == TokenType::UnaryMinus)
				{
					while (!opStack.empty() && opStack.top().type != TokenType::OpenParen &&
						   (precedence(opStack.top()) > precedence(tok) ||
							(precedence(opStack.top()) == precedence(tok) && tok.opChar != '^')))
					{
						applyOp();
					}
					opStack.push(tok);
				}
			}

			while (!opStack.empty())
				applyOp();

			return outputStack.empty() ? ExprNode{OpType::Value, 0.0, "", {}} : outputStack.top();
		}

	private:
		enum class TokenType
		{
			Number,
			Identifier,
			Function,
			Operator,
			UnaryMinus,
			OpenParen,
			CloseParen,
			Comma
		};

		struct Token
		{
			TokenType type;
			char opChar = 0;
			double numVal = 0.0;
			std::string strVal;
			int argCount = 1;
		};

		static int precedence(const Token &t)
		{
			if (t.type == TokenType::UnaryMinus)
				return 4;
			if (t.opChar == '^')
				return 3;
			if (t.opChar == '*' || t.opChar == '/')
				return 2;
			if (t.opChar == '+' || t.opChar == '-')
				return 1;
			return 0;
		}

		static bool isFunction(const std::string &name, int &argCount)
		{
			if (name == "sin" || name == "cos" || name == "exp" || name == "sqrt" || name == "tanh" || name == "abs" ||
				name == "db2lin" || name == "sound_speed" || name == "soft_clip" || name == "room_r")
			{
				argCount = (name == "room_r") ? 0 : 1;
				return true;
			}
			if (name == "room_l")
			{
				argCount = 5;
				return true;
			}
			if (name == "pluck")
			{
				argCount = 2;
				return true;
			}
			if (name == "strike")
			{
				argCount = 3;
				return true;
			}
			if (name == "bow")
			{
				argCount = 2;
				return true;
			}
			return false;
		}

		static std::vector<Token> tokenize(const std::string &expr)
		{
			std::vector<Token> tokens;
			size_t i = 0;
			bool expectUnary = true;

			while (i < expr.size())
			{
				if (std::isspace(static_cast<unsigned char>(expr[i])))
				{
					++i;
					continue;
				}

				if (expr[i] == ',')
				{
					tokens.push_back({TokenType::Comma, ',', 0.0, "", 0});
					expectUnary = true;
					++i;
				}
				else if (expr[i] == '(')
				{
					tokens.push_back({TokenType::OpenParen, '(', 0.0, "", 0});
					expectUnary = true;
					++i;
				}
				else if (expr[i] == ')')
				{
					tokens.push_back({TokenType::CloseParen, ')', 0.0, "", 0});
					expectUnary = false;
					++i;
				}
				else if (expr[i] == '+' || expr[i] == '-' || expr[i] == '*' || expr[i] == '/' || expr[i] == '^')
				{
					if (expr[i] == '-' && expectUnary)
						tokens.push_back({TokenType::UnaryMinus, '-', 0.0, "", 0});
					else
						tokens.push_back({TokenType::Operator, expr[i], 0.0, "", 0});
					expectUnary = true;
					++i;
				}
				else if (std::isdigit(static_cast<unsigned char>(expr[i])) || expr[i] == '.')
				{
					size_t start = i;
					while (i < expr.size() && (std::isdigit(static_cast<unsigned char>(expr[i])) || expr[i] == '.' ||
											   expr[i] == 'e' || expr[i] == 'E' ||
											   ((expr[i] == '-' || expr[i] == '+') && i > start && (expr[i - 1] == 'e' || expr[i - 1] == 'E'))))
						++i;
					tokens.push_back({TokenType::Number, 0, std::stod(expr.substr(start, i - start)), "", 0});
					expectUnary = false;
				}
				else if (std::isalpha(static_cast<unsigned char>(expr[i])) || expr[i] == '_')
				{
					size_t start = i;
					while (i < expr.size() && (std::isalnum(static_cast<unsigned char>(expr[i])) || expr[i] == '_'))
						++i;
					const std::string ident = expr.substr(start, i - start);

					int args = 1;
					if (isFunction(ident, args))
					{
						Token t;
						t.type = TokenType::Function;
						t.strVal = ident;
						t.argCount = args;
						tokens.push_back(t);
					}
					else
					{
						tokens.push_back({TokenType::Identifier, 0, 0.0, ident, 0});
					}
					expectUnary = false;
				}
				else
				{
					++i;
				}
			}
			return tokens;
		}
	};
} // namespace grml