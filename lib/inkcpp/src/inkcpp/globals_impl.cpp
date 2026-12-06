/* Copyright (c) 2024 Julian Benda
 *
 * This file is part of inkCPP which is released under MIT license.
 * See file LICENSE.txt or go to
 * https://github.com/JBenda/inkcpp for full license details.
 */
#include "globals_impl.h"
#include "story_impl.h"
#include "runner_impl.h"
#include "snapshot_impl.h"
#include "system.h"
#include "types.h"
#include "value.h"
#include <cstdio>
#include <cstring>
#include <new>

namespace ink::runtime::internal
{
namespace
{
class buffered_snapshot_writer
{
public:
	static constexpr size_t BUFFER_SIZE = 256;

	explicit buffered_snapshot_writer(snapshot::writer& sink)
	    : _sink(sink)
	    , _used(0)
	{
	}

	bool write(const void* data, size_t len)
	{
		if (len == 0) {
			return true;
		}
		const unsigned char* src = static_cast<const unsigned char*>(data);
		if (len <= BUFFER_SIZE - _used) {
			memcpy(_buf + _used, src, len);
			_used += len;
			if (_used == BUFFER_SIZE) {
				return flush();
			}
			return true;
		}
		if (! flush()) {
			return false;
		}
		if (len >= BUFFER_SIZE) {
			return _sink.write(src, len);
		}
		memcpy(_buf, src, len);
		_used = len;
		return true;
	}

	bool flush()
	{
		if (_used == 0) {
			return true;
		}
		bool ok = _sink.write(_buf, _used);
		_used   = 0;
		return ok;
	}

private:
	snapshot::writer& _sink;
	unsigned char     _buf[BUFFER_SIZE];
	size_t            _used;
};
} // namespace
globals_impl::globals_impl(const story_impl* story)
    : _num_containers(story->num_containers())
    , _turn_cnt{0}
    , _visit_counts(visit_count(), visit_count_null_value())
    , _owner(story)
    , _runners_start(nullptr)
    , _lists(story->list_meta())
    , _globals_initialized(false)
{
	_visit_counts.resize(_num_containers);
#ifdef INK_ENABLE_CSTD
	set_rng_seed(static_cast<uint32_t>(time(NULL)));
#endif
	if (_lists) {
		// initialize static lists
		_lists.init_static_list_flags(_owner->lists(), _variables);
	}
}

void globals_impl::visit(uint32_t container_id)
{
	_visit_counts.set(container_id, {_visit_counts[container_id].visits + 1, 0});
}

uint32_t globals_impl::visits(uint32_t container_id) const
{
	return _visit_counts[container_id].visits;
}

uint32_t globals_impl::turns() const { return _turn_cnt; }

void globals_impl::turn()
{
	++_turn_cnt;
	for (size_t i = 0; i < _visit_counts.capacity(); ++i) {
		visit_count visits = _visit_counts[i];
		if (visits.turns != -1) {
			visits.turns += 1;
			_visit_counts.set(i, visits);
		}
	}
}

uint32_t globals_impl::turns(uint32_t container_id) const
{
	return _visit_counts[container_id].turns;
}

void globals_impl::add_runner(const runner_impl* runner)
{
	// cache start of list
	auto first = _runners_start;

	// create new entry as start, linked to the previous start
	_runners_start = new runner_entry{runner, first};
}

void globals_impl::remove_runner(const runner_impl* runner)
{
	// iterate linked list
	runner_entry* prev = nullptr;
	auto          iter = _runners_start;
	while (iter != nullptr) {
		if (iter->object == runner) {
			// Fixup next pointer
			if (prev != nullptr)
				prev->next = iter->next;
			else
				_runners_start = iter->next;

			// delete
			delete iter;
			return;
		}

		// move on to next entry
		prev = iter;
		iter = iter->next;
	}
}

void globals_impl::set_variable(hash_t name, const value& val)
{
	ink::optional<value> old_var   = ink::nullopt;
	value*               p_old_var = get_variable(name);
	if (p_old_var != nullptr) {
		old_var = *p_old_var;
	}

	_variables.set(name, val);

	for (auto& callback : _callbacks) {
		if (callback.name == name) {
			if (old_var.has_value()) {
				callback.operation->call(
				    val.to_interface_value(lists()), {old_var->to_interface_value(lists())}
				);
			} else {
				callback.operation->call(val.to_interface_value(lists()), ink::nullopt);
			}
		}
	}
}

const value* globals_impl::get_variable(hash_t name) const { return _variables.get(name); }

value* globals_impl::get_variable(hash_t name) { return _variables.get(name); }

optional<ink::runtime::value> globals_impl::get_var(hash_t name) const
{
	auto* var = get_variable(name);
	if (! var) {
		return nullopt;
	}
	return {var->to_interface_value(_lists)};
}

bool globals_impl::set_var(hash_t name, const ink::runtime::value& val)
{
	auto* var = get_variable(name);
	if (! var) {
		return false;
	}
	ink::runtime::value old_val = var->to_interface_value(lists());

	bool ret = false;
	if (val.type == ink::runtime::value::Type::String) {
		if (! (var->type() == value_type::none || var->type() == value_type::string)) {
			return false;
		}
		size_t size = 0;
		char*  ptr;
		for (const char* i = val.get<runtime::value::Type::String>(); *i; ++i) {
			++size;
		}
		char* new_string = strings().create(size + 1);
		strings().mark_used(new_string);
		ptr = new_string;
		for (const char* i = val.get<runtime::value::Type::String>(); *i; ++i) {
			*ptr++ = *i;
		}
		*ptr = 0;
		*var = value{}.set<value_type::string>(static_cast<const char*>(new_string), true);
		ret  = true;
	} else {
		ret = var->set(val);
	}

	for (auto& callback : _callbacks) {
		if (callback.name == name) {
			callback.operation->call(val, {old_val});
		}
	}

	return ret;
}

void globals_impl::internal_observe(hash_t name, callback_base* callback)
{
	_callbacks.push() = Callback{name, callback};
	if (_globals_initialized) {
		value* p_var = _variables.get(name);
		inkAssert(
		    p_var != nullptr,
		    "Global variable to observe does not exists after initiliazation. This variable will "
		    "therofe not get any value."
		);
		callback->call(p_var->to_interface_value(lists()), ink::nullopt);
	}
}

void globals_impl::initialize_globals(runner_impl* run)
{
	// If no way to move there, then there are no globals.
	if (! run->move_to(hash_string("global decl"))) {
		_globals_initialized = true;
		return;
	}

	// execute one line to startup the globals
	run->getline_silent();
	_globals_initialized = true;
}

void globals_impl::gc()
{
	// Mark all strings as unused
	_strings.clear_usage();
	_lists.clear_usage();

	// Iterate runners and mark their strings
	auto iter = _runners_start;
	while (iter != nullptr) {
		iter->object->mark_used(_strings, _lists);
		iter = iter->next;
	}

	// Mark our own strings
	_variables.mark_used(_strings, _lists);

	// run garbage collection
	_strings.gc();
	_lists.gc();
}

void globals_impl::save()
{
	_visit_counts.save();
	_variables.save();
	_rng_backup = _rng.get_state();
}

void globals_impl::restore()
{
	_visit_counts.restore();
	_variables.restore();
	_rng.srand(_rng_backup);
}

void globals_impl::forget()
{
	_visit_counts.forget();
	_variables.forget();
}

snapshot* globals_impl::create_snapshot() const { return new snapshot_impl(*this); }

size_t globals_impl::compute_snapshot_size() const
{
	snapshot_interface::snapper snapper(strings(), _owner->string(0));
	bool                        migratable = can_be_migrated();
	size_t                      runner_cnt = 0;

	size_t length = snap(nullptr, snapper);
	for (auto node = _runners_start; node; node = node->next) {
		length += node->object->snap(nullptr, snapper);
		migratable = migratable && node->object->can_be_migrated();
		++runner_cnt;
	}
	if (migratable) {
		length += _owner->list_meta_size();
	}

	return snapshot_impl::file_size(length, runner_cnt, migratable);
}

size_t globals_impl::stream_snapshot_to(snapshot::writer& w) const
{
	snapshot_interface::snapper snapper(strings(), _owner->string(0));
	bool                        migratable = can_be_migrated();

	// Pass 1: dry run to calculate sizes
	size_t globals_size = snap(nullptr, snapper);

	// Collect runner sizes (stories in inkcpp generally have 1 runner, max a few)
	static constexpr size_t MAX_RUNNERS = 16;
	size_t runner_sizes[MAX_RUNNERS];
	size_t runner_cnt = 0;
	for (auto node = _runners_start; node; node = node->next) {
		if (runner_cnt >= MAX_RUNNERS) {
			return 0;
		}
		runner_sizes[runner_cnt] = node->object->snap(nullptr, snapper);
		migratable = migratable && node->object->can_be_migrated();
		++runner_cnt;
	}

	size_t list_meta_sz = migratable ? _owner->list_meta_size() : 0;

	// Total length calculation
	size_t payload_len = globals_size;
	for (size_t i = 0; i < runner_cnt; ++i) {
		payload_len += runner_sizes[i];
	}
	payload_len += list_meta_sz;

	size_t total_length = snapshot_impl::file_size(payload_len, runner_cnt, migratable);

	buffered_snapshot_writer bw(w);

	// Write Header
	snapshot_impl::header hdr;
	memset(&hdr, 0, sizeof(hdr));
	hdr.num_runners = static_cast<uint32_t>(runner_cnt);
	hdr.length      = static_cast<uint32_t>(total_length);
	hdr.hash        = _owner->hash();
	hdr.migratable  = migratable;
	hdr.version     = snapshot_impl::SNAPSHOT_VERSION;

	if (! bw.write(&hdr, sizeof(hdr))) {
		return 0;
	}

	// Write Lookup Table
	size_t   num_offsets = runner_cnt + 1 + (migratable ? 1 : 0);
	uint32_t offsets[MAX_RUNNERS + 2];
	uint32_t off = static_cast<uint32_t>(sizeof(hdr) + num_offsets * sizeof(uint32_t));
	offsets[0]   = off;
	off += static_cast<uint32_t>(globals_size);
	for (size_t i = 0; i < runner_cnt; ++i) {
		offsets[1 + i] = off;
		off += static_cast<uint32_t>(runner_sizes[i]);
	}
	if (migratable) {
		offsets[1 + runner_cnt] = off;
	}

	if (! bw.write(offsets, num_offsets * sizeof(uint32_t))) {
		return 0;
	}

	// Stream Globals payload piecewise (avoiding a contiguous globals_size alloc
	// that can fail on fragmented PSRAM-less heaps). Order must match
	// globals_impl::snap(): turn_cnt, story_seed, rng state, visit_counts,
	// container hashes, strings, lists, variables. Byte-identical output.
	if (globals_size > 0) {
		size_t check = 0;

		// turn_cnt, story_seed, rng state
		if (! bw.write(&_turn_cnt, sizeof(_turn_cnt))) {
			return 0;
		}
		check += sizeof(_turn_cnt);
		if (! bw.write(&_story_seed, sizeof(_story_seed))) {
			return 0;
		}
		check += sizeof(_story_seed);
		uint32_t rng_state = _rng.get_state();
		if (! bw.write(&rng_state, sizeof(rng_state))) {
			return 0;
		}
		check += sizeof(rng_state);

		// visit_counts (dominant allocation for container-heavy stories; no heap)
		size_t vc_bytes = _visit_counts.snap_to_writer(bw);
		if (vc_bytes == 0) {
			printf("[inkcpp] stream_snapshot_to: visit_counts stream failed\n");
			return 0;
		}
		check += vc_bytes;

		// container hashes (buffered via bw, no heap)
		for (unsigned i = 0; i < _visit_counts.capacity(); ++i) {
			hash_t h = _owner->container_data(i)._hash;
			if (! bw.write(&h, sizeof(h))) {
				return 0;
			}
			check += sizeof(h);
		}

		// strings / lists / variables via small per-part buffers
		auto stream_part = [&](size_t part_size, const char* part_name, auto snap_fn) -> bool {
			if (part_size == 0) {
				return true;
			}
			unsigned char* buf = new (std::nothrow) unsigned char[part_size];
			if (! buf) {
				printf(
				    "[inkcpp] stream_snapshot_to: FAILED to alloc %s buf (%u bytes)\n",
				    part_name, (unsigned) part_size
				);
				return false;
			}
			snap_fn(buf);
			bool ok = bw.write(buf, part_size);
			delete[] buf;
			if (! ok) {
				return false;
			}
			check += part_size;
			return true;
		};

		size_t strings_size = _strings.snap(nullptr, snapper);
		if (! stream_part(strings_size, "strings", [&](unsigned char* b) {
			    _strings.snap(b, snapper);
		    })) {
			return 0;
		}
		size_t lists_size = _lists.snap(nullptr, snapper);
		if (! stream_part(lists_size, "lists", [&](unsigned char* b) {
			    _lists.snap(b, snapper);
		    })) {
			return 0;
		}
		size_t vars_size = _variables.snap(nullptr, snapper);
		if (! stream_part(vars_size, "vars", [&](unsigned char* b) {
			    _variables.snap(b, snapper);
		    })) {
			return 0;
		}

		if (check != globals_size) {
			printf(
			    "[inkcpp] stream_snapshot_to: globals piecewise size mismatch (%u vs %u)\n",
			    (unsigned) check, (unsigned) globals_size
			);
			return 0;
		}
	}

	// Stream Runner payloads
	size_t ri = 0;
	for (auto node = _runners_start; node; node = node->next, ++ri) {
		size_t rsz = runner_sizes[ri];
		if (rsz > 0) {
			unsigned char* buf = new (std::nothrow) unsigned char[rsz];
			if (! buf) {
				printf(
				    "[inkcpp] stream_snapshot_to: FAILED to alloc runner buf (%u bytes)\n",
				    (unsigned) rsz
				);
				return 0;
			}
			node->object->snap(buf, snapper);
			bool ok = bw.write(buf, rsz);
			delete[] buf;
			if (! ok) {
				return 0;
			}
		}
	}

	// Stream List Metadata (already resident in memory)
	if (migratable && list_meta_sz > 0) {
		if (! bw.write(_owner->list_meta(), list_meta_sz)) {
			return 0;
		}
	}

	if (! bw.flush()) {
		return 0;
	}

	return total_length;
}

bool globals_impl::can_be_migrated() const
{
	return _visit_counts.can_be_migrated() && _strings.can_be_migrated() && _lists.can_be_migrated()
	    && _variables.can_be_migrated();
}

size_t globals_impl::snap(unsigned char* data, const snapper& snapper) const
{
	unsigned char* ptr = data;
	inkAssert(_num_containers == _visit_counts.capacity(), "Should be equal!");
	inkAssert(
	    _globals_initialized,
	    "Only support snapshot of globals with runner! or you don't need a snapshot for this state"
	);
	ptr = snap_write(ptr, _turn_cnt, data != nullptr);
	ptr = snap_write(ptr, _story_seed, data != nullptr);
	ptr = snap_write(ptr, _rng.get_state(), data != nullptr);
	ptr += _visit_counts.snap(data ? ptr : nullptr, snapper);
	for (unsigned i = 0; i < _visit_counts.capacity(); ++i) {
		ptr = snap_write(ptr, _owner->container_data(i)._hash, data != nullptr);
	}
	ptr += _strings.snap(data ? ptr : nullptr, snapper);
	ptr += _lists.snap(data ? ptr : nullptr, snapper);
	ptr += _variables.snap(data ? ptr : nullptr, snapper);
	return static_cast<size_t>(ptr - data);
}

const unsigned char* globals_impl::snap_load(const unsigned char* ptr, const loader& loader)
{
	_globals_initialized = true;
	ptr                  = snap_read(ptr, _turn_cnt);
	ptr                  = snap_read(ptr, _story_seed);
	uint32_t rng_state;
	ptr = snap_read(ptr, rng_state);
	_rng.srand(rng_state);
	ptr                 = _visit_counts.snap_load(ptr, loader);
	size_t old_capacity = _visit_counts.loaded_capacity();
	// shuffle values if needed
	if (loader.migrate) {
		// extend array if needed
		if (_visit_counts.capacity() < _owner->num_containers()) {
			_visit_counts.resize(_owner->num_containers());
		}
		_visit_counts.save();
		for (size_t i = 0; i < old_capacity; ++i) {
			_visit_counts.set(i, visit_count());
		}
	}

	inkAssert(
	    _visit_counts.capacity() >= _owner->num_containers(),
	    "Missmatching number of tracked containers."
	);
	for (size_t i = 0; i < old_capacity; ++i) {
		hash_t path;
		ptr = snap_read(ptr, path);
		if (! loader.migrate) {
			// Not migrating, so this is the story the snapshot was taken from and the counts were loaded
			// in container order. The stored hash only confirms that; it cannot be used to look the
			// container up again. A tracked container without a name of its own (a sequence) stores
			// hash 0, and named containers below an indexed one can share a name, so the lookup finds
			// nothing or a different container.
			inkAssert(i < _owner->num_containers(), "Container index exceeds story containers");
			inkAssert(
			    _owner->container_data(static_cast<container_t>(i))._hash == path,
			    "Snapshot does not match this story: tracked container %u differs.", ( unsigned ) i
			);
			continue;
		}
		container_t c_id         = ~0U;
		ip_t        container_ip = path != 0 ? _owner->find_offset_for(path) : nullptr;
		bool        found        = container_ip != nullptr
		          && _owner->find_container_id(
		              static_cast<uint32_t>(container_ip - _owner->instructions()), c_id
		          );
		if (found) {
			_visit_counts.set(c_id, _visit_counts.get_old(i));
		}
	}
	if (loader.migrate) {
		_visit_counts.forget();
		_visit_counts.resize(_num_containers);
	}
	inkAssert(
	    _num_containers == _visit_counts.capacity(),
	    "errer when loading visit counts, story file dont match snapshot!"
	);
	ptr = _strings.snap_load(ptr, loader);
	ptr = _lists.snap_load(ptr, loader);
	ptr = _variables.snap_load(ptr, loader);
	return ptr;
}

bool globals_impl::migrate_new_globals(
    const loader& loader, globals_impl& new_globals, const char* list_metadata
)
{
	if (! _variables.migrate(new_globals._variables)) {
		return false;
	}
	if (_lists && ! loader.old_ref_table) {
		if (! _lists.create_match_lut(
		        list_metadata, loader.list_list_matches, loader.list_value_matches, loader.old_ref_table
		    )) {
			return false;
		}
	}
	if (_lists) {
		_lists.init_static_list_flags(_owner->lists(), _variables);
		if (! _lists.migrate_variables(
		        loader.list_old_new_map, loader.list_list_matches, loader.list_value_matches,
		        *loader.old_ref_table, _variables
		    )) {
			return false;
		}
	}
	return true;
}

config::statistics::global globals_impl::statistics() const
{
	return {
	    _variables.statistics(), _callbacks.statistics(), _lists.statistics(), _strings.statistics()
	};
}

} // namespace ink::runtime::internal
