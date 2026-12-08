#!/usr/bin/python3
import json

print(json.dumps([
    {"id": "fedora", "name": "Fedora 44", "is_enabled": True},
    {"id": "updates", "name": "Fedora updates", "is_enabled": True},
    {"id": "example-third-party", "name": "Example repository", "is_enabled": False},
    {"id": "invalid id", "name": "Invalid id", "is_enabled": True},
    {"id": "invalid-state", "name": "Invalid state", "is_enabled": "yes"},
]))
