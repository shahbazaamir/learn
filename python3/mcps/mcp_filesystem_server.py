from pathlib import Path
from fastmcp import FastMCP

mcp = FastMCP("filesystem")


@mcp.tool()
def read_file(path: str) -> str:
    """Read the complete contents of a file given its path."""
    try:
        with open(path, "r", encoding="utf-8") as f:
            return f.read()
    except FileNotFoundError:
        return f"ERROR: File not found — {path}"
    except Exception as e:
        return f"ERROR reading file: {e}"


@mcp.tool()
def list_files(path: str = ".") -> str:
    """List all files recursively under a directory."""
    try:
        files = [str(p) for p in Path(path).rglob("*") if p.is_file()]
        return "\n".join(files) if files else "No files found."
    except Exception as e:
        return f"ERROR listing files: {e}"


@mcp.tool()
def write_file(path: str, content: str) -> str:
    """Write content to a file at the given path. Creates parent directories if they do not exist. Overwrites if the file already exists."""
    try:
        p = Path(path)
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(content, encoding="utf-8")
        return f"File written successfully: {path}"
    except Exception as e:
        return f"ERROR writing file: {e}"


@mcp.tool()
def create_directory(path: str) -> str:
    """Create a directory (and any missing parent directories) at the given path."""
    try:
        Path(path).mkdir(parents=True, exist_ok=True)
        return f"Directory created: {path}"
    except Exception as e:
        return f"ERROR creating directory: {e}"


if __name__ == "__main__":
    mcp.run()  # stdio transport — compatible with Kiro, Claude Desktop, etc.
