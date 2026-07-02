#!/usr/bin/env bash
set -e

echo "=================================================="
echo "          RUNNING EXTENDED REDIS TESTS            "
echo "=================================================="

# 1) Start clean
redis-cli -p 6379 FLUSHALL

# 2) Key/Value with spaces and colons
echo -e "\nTesting spaces and colons in Strings:"
redis-cli -p 6379 SET "first name" "Selcuk Ata"
redis-cli -p 6379 GET "first name"

# 3) Lists with spaces and colons
echo -e "\nTesting spaces in Lists:"
redis-cli -p 6379 RPUSH "fruit list" "sweet apple" "yellow banana" "sour lemon"
redis-cli -p 6379 LGET "fruit list"

# 4) Hashes with spaces and colons
echo -e "\nTesting spaces and colons in Hashes:"
redis-cli -p 6379 HSET "user:profile" "full name" "John Doe" "email:address" "john:doe@example.com"
redis-cli -p 6379 HGETALL "user:profile"

# 5) LRANGE Command
echo -e "\nTesting LRANGE:"
redis-cli -p 6379 RPUSH "num list" "10" "20" "30" "40" "50"
echo "LRANGE 1 3 (Expected: 20, 30, 40):"
redis-cli -p 6379 LRANGE "num list" 1 3
echo "LRANGE -2 -1 (Expected: 40, 50):"
redis-cli -p 6379 LRANGE "num list" -2 -1

# 6) TTL and PERSIST Commands
echo -e "\nTesting TTL and PERSIST:"
redis-cli -p 6379 SET "ttl:key" "temporary"
redis-cli -p 6379 EXPIRE "ttl:key" 15
echo "TTL immediately (Expected: ~15):"
redis-cli -p 6379 TTL "ttl:key"
redis-cli -p 6379 PERSIST "ttl:key"
echo "TTL after PERSIST (Expected: -1):"
redis-cli -p 6379 TTL "ttl:key"

# 7) Expiration Lazy Eviction
echo -e "\nTesting Lazy Expiration Eviction:"
redis-cli -p 6379 SET "expire:key" "temporary"
redis-cli -p 6379 EXPIRE "expire:key" 2
echo "GET immediately (Expected: temporary):"
redis-cli -p 6379 GET "expire:key"
echo "Sleeping for 3 seconds..."
sleep 3
echo "GET after sleep (Expected: nil):"
redis-cli -p 6379 GET "expire:key"

echo -e "\nAll online interface tests completed successfully!"
