package main

import (
	"errors"
	"fmt"
	"io"
	"strconv"
	"strings"
)

var errHelp = errors.New("help")

type flagDef struct {
	name       string
	aliases    []string
	takesValue bool
	meta       string
	help       string
	set        func(string) error
}

type command struct {
	name  string
	usage string
	brief string
	flags []*flagDef
}

func (c *command) find(name string) *flagDef {
	for _, def := range c.flags {
		if def.name == name {
			return def
		}
		for _, alias := range def.aliases {
			if alias == name {
				return def
			}
		}
	}
	return nil
}

func (c *command) parse(args []string) ([]string, error) {
	positional := make([]string, 0, len(args))
	for i := 0; i < len(args); i++ {
		arg := args[i]
		if arg == "--" {
			positional = append(positional, args[i+1:]...)
			break
		}
		if arg == "-" || !strings.HasPrefix(arg, "-") {
			positional = append(positional, arg)
			continue
		}

		raw := strings.TrimLeft(arg, "-")
		if raw == "" {
			return nil, fmt.Errorf("无效参数: %q", arg)
		}
		name, inline, hasInline := strings.Cut(raw, "=")
		if name == "h" || name == "help" {
			return nil, errHelp
		}

		def := c.find(name)
		if def == nil {
			return nil, fmt.Errorf("未知参数: %s", arg)
		}

		if !def.takesValue {
			value := "true"
			if hasInline {
				value = inline
			}
			if err := def.set(value); err != nil {
				return nil, fmt.Errorf("参数 --%s: %w", name, err)
			}
			continue
		}

		value := inline
		if !hasInline {
			if i+1 >= len(args) {
				return nil, fmt.Errorf("参数 --%s 缺少取值", name)
			}
			i++
			value = args[i]
		}
		if err := def.set(value); err != nil {
			return nil, fmt.Errorf("参数 --%s: %w", name, err)
		}
	}
	return positional, nil
}

func (c *command) printHelp(w io.Writer) {
	usage := strings.TrimSpace(c.usage)
	if usage != "" {
		fmt.Fprintf(w, "用法: cthermal %s %s\n", c.name, usage)
	} else {
		fmt.Fprintf(w, "用法: cthermal %s\n", c.name)
	}
	if c.brief != "" {
		fmt.Fprintln(w)
		fmt.Fprintln(w, c.brief)
	}
	if len(c.flags) > 0 {
		fmt.Fprintln(w)
		fmt.Fprintln(w, "参数:")
		for _, def := range c.flags {
			names := "--" + def.name
			for _, alias := range def.aliases {
				if len(alias) == 1 {
					names = "-" + alias + ", " + names
				} else {
					names = "--" + alias + ", " + names
				}
			}
			line := "  " + names
			if def.takesValue {
				meta := def.meta
				if meta == "" {
					meta = "VALUE"
				}
				line += " " + meta
			}
			fmt.Fprintf(w, "%-32s %s\n", line, def.help)
		}
		fmt.Fprintf(w, "%-32s %s\n", "  -h, --help", "显示本帮助")
	}
}

func parseCommand(cmd *command, args []string, out, errOut io.Writer) ([]string, int, bool) {
	pos, err := cmd.parse(args)
	if err == nil {
		return pos, 0, true
	}
	if errors.Is(err, errHelp) {
		cmd.printHelp(out)
		return nil, 0, false
	}
	fmt.Fprintf(errOut, "[错误] %v\n\n", err)
	cmd.printHelp(errOut)
	return nil, 2, false
}

func rejectPositionals(pos []string, errOut io.Writer) int {
	if len(pos) == 0 {
		return 0
	}
	fmt.Fprintf(errOut, "[错误] 不接受位置参数: %s\n", strings.Join(pos, " "))
	return 2
}

func parseBoolFlag(value string) (bool, error) {
	switch strings.ToLower(strings.TrimSpace(value)) {
	case "on", "1", "true", "yes":
		return true, nil
	case "off", "0", "false", "no":
		return false, nil
	default:
		return false, fmt.Errorf("无效布尔值: %q（支持 on/off/1/0/true/false/yes/no）", value)
	}
}

func stringFlag(p *string) func(string) error {
	return func(value string) error {
		*p = value
		return nil
	}
}

func optStringFlag(p **string) func(string) error {
	return func(value string) error {
		v := value
		*p = &v
		return nil
	}
}

func boolFlag(p *bool) func(string) error {
	return func(value string) error {
		v, err := parseBoolFlag(value)
		if err != nil {
			return err
		}
		*p = v
		return nil
	}
}

func optBoolFlag(p **bool) func(string) error {
	return func(value string) error {
		v, err := parseBoolFlag(value)
		if err != nil {
			return err
		}
		*p = &v
		return nil
	}
}

func intFlag(p *int) func(string) error {
	return func(value string) error {
		v, err := strconv.Atoi(strings.TrimSpace(value))
		if err != nil {
			return fmt.Errorf("无效整数: %q", value)
		}
		*p = v
		return nil
	}
}

func floatFlag(p *float64) func(string) error {
	return func(value string) error {
		v, err := strconv.ParseFloat(strings.TrimSpace(value), 64)
		if err != nil {
			return fmt.Errorf("无效数值: %q", value)
		}
		*p = v
		return nil
	}
}

func optFloatFlag(p **float64) func(string) error {
	return func(value string) error {
		v, err := strconv.ParseFloat(strings.TrimSpace(value), 64)
		if err != nil {
			return fmt.Errorf("无效数值: %q", value)
		}
		*p = &v
		return nil
	}
}

func appendStringFlag(p *[]string) func(string) error {
	return func(value string) error {
		*p = append(*p, value)
		return nil
	}
}

func choiceFlag(p *string, choices ...string) func(string) error {
	return func(value string) error {
		for _, choice := range choices {
			if value == choice {
				*p = value
				return nil
			}
		}
		return fmt.Errorf("无效取值 %q（支持 %s）", value, strings.Join(choices, "/"))
	}
}
