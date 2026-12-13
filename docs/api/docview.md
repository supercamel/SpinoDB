# DocView

DocView is used to traverse JSON DOM objects and to retrieve values from the DOM without copying or modifying it. 

DocView nodes can represent any JSON type. In Spino these types are listed in a struct call SpinoVALUETYPE. 

The possible values are

* SPINO_VALUETYPE_INT
* SPINO_VALUETYPE_UINT
* SPINO_VALUETYPE_DOUBLE
* SPINO_VALUETYPE_BOOL
* SPINO_VALUETYPE_STRING
* SPINO_VALUETYPE_ARRAY
* SPINO_VALUETYPE_OBJECT
* SPINO_VALUETYPE_NULL
* SPINO_VALUETYPE_UNDEFINED

In Vala and Python, the types are Spino.ValueType.INT, Spino.ValueType.UINT etc

## get_int

    `gint64 spino_docview_get_int(SpinoDocView* self)`

Returns the int value of self. The DocView node must be of type int.

## get_uint

    `guint64 spino_docview_get_uint(SpinoDocView* self)`

Returns the uint value of self. The DocView must be of type uint.

## get_double

    `double spino_docview_get_double(SpinoDocView* self)`

Returns the double value of self. The DocView must be of type double.

## get_bool

    `gboolean spino_docview_get_bool(SpinoDocView* self)`

Returns the boolean value of self. The DocView must be of type bool.

## get_string

    `gchar* spino_docview_get_string(SpinoDocView* self)`

Returns an owned string copy or `NULL` for a non-string value. C callers free the copy with `g_free()`.

## get_value_type

    `SpinoVALUETYPE spino_docview_get_value_type(SpinoDocView* self)`

Returns the VALUETYPE of the DocView.

## has_member

    `gboolean spino_docview_has_member(SpinoDocView* self, const gchar* name)`

Returns true if the docview is an object and has a member called 'name'

## get_member_type

    `SpinoVALUETYPE spino_docview_get_member_type(SpinoDocView* self, const gchar* name)`

Returns the VALUETYPE of a member. If self is not an object or name does not exist, SPINO_VALUETYPE_UNDEFINED is returned.

## get_int_member

    `gint64 spino_docview_get_int_member(SpinoDocView* self, const gchar* name)`

Returns the signed 64-bit integer value. A missing, non-integer or out-of-range member returns -1.

## get_uint_member

    `guint64 spino_docview_get_uint_member(SpinoDocView* self, const gchar* name)`

Returns the unsigned 64-bit integer value. A missing, non-integer or negative member returns 0.

## get_bool_member

    `gboolean spino_docview_get_bool_member(SpinoDocView* self, const gchar* name)`

Gets a bool value from a member. self must be an object, name must exist and be of type bool.

## get_double_member

    `double spino_docview_get_double_member(SpinoDocView* self, const gchar* name)`

Gets a double value from a member. self must be an object, name must exist and be of type double.

## get_string_member

    `gchar* spino_docview_get_string_member(SpinoDocView* self, const gchar* name)`

Returns an owned string copy or `NULL` if the member is absent or has a different type. C callers free the copy with `g_free()`.

## get_member

    `SpinoDocView* spino_docview_get_member(SpinoDocView* self, const gchar* name)`

Returns a view of the member or `NULL` if absent.

## member_begin

    `SpinoMemberIterator* spino_docview_member_begin(SpinoDocView* self)`

Returns a MemberIterator to the first member of self. Self must of type object. 

## member_end

    `SpinoMemberIterator* spino_docview_member_end(spinoDocView* self)`

Returns a MemberIterator to the last member of self. Self must of type object.

## get_element

    `SpinoDocView* spino_docview_get_element(SpinoDocView* self, gsize index)`

Returns a view of the array element or `NULL` if absent.

## begin

    `SpinoValueIterator* spino_docview_begin(SpinoDocView* self)`

Returns a ValueIterator to the first element of self. self must be of type array.

## end

    `SpinoValueIterator* spino_docview_end(SpinoDocView* self)`

Returns a ValueIterator to the last element of self. self must be of type array.

## compare
    
    `gboolean spino_docview_compare(SpinoDocView* self, SpinoDocView* other)`

Return true if the two DocViews are of comparable types and are equal, otherwise false.

## stringify

    `gchar* spino_docview_stringify(SpinoDocView* self)`

Turns the DocView into a JSON string representation.




